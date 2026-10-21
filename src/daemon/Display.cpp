/***************************************************************************
 * SPDX-FileCopyrightText: 2014-2015 Pier Luigi Fiorini <pierluigi.fiorini@gmail.com>
 * SPDX-FileCopyrightText: 2014 Martin Bříza <mbriza@redhat.com>
 * SPDX-FileCopyrightText: 2013 Abdurrahman AVCI <abdurrahmanavci@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the
 * Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 ***************************************************************************/

#include "Display.h"

#include "DaemonApp.h"
#include "DisplayManager.h"
#include "Greeter.h"
#include "MainConfigLoader.h"
#include "Seat.h"
#include "SocketServer.h"

#include <QDebug>
#include <QFile>
#include <QLocalSocket>
#include <QTimer>

#include <pwd.h>
#include <sys/time.h>
#include <unistd.h>

#include <fcntl.h>
#include <sys/ioctl.h>

#include "Constants.h"
#include "SessionRunner.h"
#include "VirtualTerminal.h"
#include "config.h"

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

static int s_ttyFailures = 0;

namespace PLASMALOGIN
{
Display::Display(Seat *parent)
    : QObject(parent)
    , m_auth(new Auth(this))
    , m_seat(parent)
    , m_socketServer(new SocketServer(this))
    , m_greeter(new Greeter(this))
{
    if (seat()->canTTY()) {
        m_terminalId = seat()->availableVt();
    }
    qDebug("Using VT %d", m_terminalId.tty());

    // respond to authentication requests
    m_auth->setVerbose(true);
    connect(m_auth, &Auth::requestChanged, this, &Display::slotRequestChanged);
    connect(m_auth, &Auth::authentication, this, &Display::slotAuthenticationFinished);
    connect(m_auth, &Auth::finished, this, &Display::slotHelperFinished);
    connect(m_auth, &Auth::info, this, &Display::slotAuthInfo);
    connect(m_auth, &Auth::error, this, &Display::slotAuthError);

    // connect login signal
    connect(m_socketServer, &SocketServer::login, this, &Display::login);

    // connect login result signals
    connect(this, &Display::loginFailed, m_socketServer, &SocketServer::loginFailed);
    connect(this, &Display::loginSucceeded, m_socketServer, &SocketServer::loginSucceeded);

    connect(m_greeter, &Greeter::failed, this, &Display::stop);
    connect(m_greeter, &Greeter::ttyFailed, this, [this] {
        ++s_ttyFailures;
        if (s_ttyFailures > 5) {
            QCoreApplication::exit(23);
        }
        // It might be the case that we are trying a tty that has been taken over by a
        // different process. In such a case, switch back to the initial one and try again.
        VirtualTerminal::jumpToVt(PLASMALOGIN_INITIAL_VT, true);
        stop();
    });
}

Display::~Display()
{
    disconnect(m_auth, &Auth::finished, this, &Display::slotHelperFinished);
    stop();
}

int Display::terminalId() const
{
    return (m_auth->isActive() && m_sessionTerminalId.isValid() ? m_sessionTerminalId : m_terminalId).tty();
}

QString Display::sessionType() const
{
    return "wayland";
}

Seat *Display::seat() const
{
    return m_seat;
}

void Display::setAutoLogin(const QString &user, const QString &session)
{
    m_autologinUser = user;
    m_autologinSession = Session();
    if (user.isEmpty()) {
        return;
    }

    m_autologinSession = Session::create(Session::WaylandSession, session);
    if (!m_autologinSession.isValid()) {
        m_autologinSession = Session::create(Session::X11Session, session);
    }
    if (!m_autologinSession.isValid()) {
        qCritical() << "Unable to find autologin session entry" << session << "for user" << user << "on seat" << seat()->name()
                    << "— falling back to the greeter";
    }
}

[[nodiscard]] bool Display::isGreeter() const
{
    return m_greeter && m_greeter->isRunning();
}

bool Display::start()
{
    if (m_started) {
        return true;
    }

    m_started = true;

    // Handle autologin early, unless it needs the display server to be up
    // (rootful X + X11 autologin session).
    if (m_autologinSession.isValid()) {
        m_auth->setAutologin(true);
        if (startAuth(m_autologinUser, QString(), m_autologinSession)) {
            return true;
        } else {
            return handleAutologinFailure();
        }
    }

    // no reason for this to be queued, other than porting
    QMetaObject::invokeMethod(this, &Display::displayServerStarted, Qt::QueuedConnection);
    return true;
}

void Display::startSocketServerAndGreeter()
{
    // start socket server
    m_socketServer->start(QString());
    // change the owner and group of the socket to avoid permission denied errors
    struct passwd *pw = getpwnam("plasmalogin");
    if (pw) {
        if (chown(qPrintable(m_socketServer->socketAddress()), pw->pw_uid, pw->pw_gid) == -1) {
            qWarning() << "Failed to change owner of the socket";
            return;
        }
    }

    m_greeter->setSocket(m_socketServer->socketAddress());

    // start greeter
    // Make sure we are on the greeter VT or else kwin won't be able to start correctly because it doesn't have device
    // permissions and whatnot.
    VirtualTerminal::jumpToVt(m_terminalId.tty(), true);
    m_greeter->start();
}

bool Display::handleAutologinFailure()
{
    qWarning() << "Autologin failed!";
    m_auth->setAutologin(false);
    // For late autologin handling only the greeter needs to be started.

    QMetaObject::invokeMethod(this, &Display::displayServerStarted, Qt::QueuedConnection);
    return true;
}

void Display::displayServerStarted()
{
    // log message
    qDebug() << "Display server started.";

    startSocketServerAndGreeter();
}

void Display::stop()
{
    // check flag
    if (!m_started) {
        return;
    }

    // stop the greeter
    m_greeter->stop();

    m_auth->stop();

    // stop socket server
    m_socketServer->stop();

    // reset flag
    m_started = false;

    // emit signal
    emit stopped();
}

void Display::login(QLocalSocket *socket, const QString &user, const QString &password, const Session &session)
{
    m_socket = socket;

    // the PLASMALOGIN user has special privileges that skip password checking so that we can load the greeter
    // block ever trying to log in as the PLASMALOGIN user
    if (user == QLatin1String("plasmalogin")) {
        emit loginFailed(m_socket);
        return;
    }

    // authenticate
    startAuth(user, password, session);
}

bool Display::startAuth(const QString &user, const QString &password, const Session &session)
{
    qDebug() << "start auth" << "user" << session.isValid() << session.exec();

    if (m_auth->isActive()) {
        qWarning() << "Existing authentication ongoing, aborting";
        return false;
    }

    m_passPhrase = password;

    m_reuseSessionId = seat()->reusableSessionId(user);

    if (!m_reuseSessionId.isNull()) {
        // for a different user, the reused session details can also be different
        m_sessionName.clear();
        m_sessionTerminalId = {};

        qDebug() << "Trying to reuse existing session for user" << user;
        m_auth->setUser(user);
        m_auth->setSession({});
        m_auth->start();
        return true;
    }

    qDebug() << "No reusable session found for user" << user;

    // sanity check for new session
    if (!session.isValid()) {
        qCritical() << "Invalid session" << session.fileName();
        return false;
    }

    if (session.xdgSessionType().isEmpty()) {
        qCritical() << "Failed to find XDG session type for session" << session.fileName();
        return false;
    }
    if (session.exec().isEmpty()) {
        qCritical() << "Failed to find command for session" << session.fileName();
        return false;
    }

    // save session desktop file name, we'll use it to set the
    // last session later, in slotAuthenticationFinished()
    m_sessionName = session.fileName();

    m_sessionTerminalId = {m_terminalId.tty(), m_terminalId.ttyFd().duplicate()};

    if (m_greeter->isRunning()) {
        // Create a new VT when we need to have another compositor running
        if (seat()->canTTY()) {
            m_sessionTerminalId = VirtualTerminal::setUpNewVt();
        }
    }

    // some information
    qDebug() << "Session" << m_sessionName << "selected, command:" << session.exec() << "for VT" << m_sessionTerminalId.tty() << session.xdgSessionType();

    QProcessEnvironment env;
    env.insert(QStringLiteral("DESKTOP_SESSION"), session.desktopSession());
    if (!session.desktopNames().isEmpty()) {
        env.insert(QStringLiteral("XDG_CURRENT_DESKTOP"), session.desktopNames());
    }
    env.insert(QStringLiteral("XDG_SESSION_CLASS"), QStringLiteral("user"));
    env.insert(QStringLiteral("XDG_SESSION_TYPE"), session.xdgSessionType());
    if (m_sessionTerminalId.isValid()) {
        env.insert(QStringLiteral("XDG_VTNR"), QString::number(m_sessionTerminalId.tty()));
    }
    env.insert(QStringLiteral("XDG_SESSION_DESKTOP"), session.desktopNames());

    // Pass the password **safely** into the PAM session opened by systemd.
    // This involves some trickery. We first encrypt the password using systemd-creds
    // and then pass it as SetCredential instead of SetCredentialEncrypted.
    // This prevents systemd from decrypting it automatically and leaving the
    // plaintext password for the entire user session to see.
    // Inside pam_plasmalogin_loadkey we then pick up the encrypted credential
    // and decrypt it (we are still in system-scope at that point, so that works).
    // We then have the decrypted password to set as PAM_AUTHTOK.
    //
    // The credential is never decrypted in the filesystem and since it is encrypted as system credential the user cannot decrypt it on their own.
    // For extra safety we also set a very short expiration time.
    //
    // Requirement is of course that pam_plasmalogin_loadkey is loaded as first module.
    //
    // This is loosely based on what systemd itself does (loading pam.authtok.*) and what pam_systemd_loadkey does (injecting the authtok).
    // Our approach is neither leaking the credential to the session nor subject to race conditions though.
    QString credentialName = u"encrypted.system.pam.authtok.plasmalogin"_s;
    auto credential = [&] {
        QProcess proc;
        proc.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        proc.setProgram("systemd-creds");
        proc.setArguments({
            u"--system"_s,
            u"--name="_s + credentialName,
            u"--not-after=+8s"_s, // should be plenty of time for us to pick up the credential
            u"encrypt"_s,
            u"-"_s, // stdin
            u"-"_s, // stdout
        });
        proc.start();
        proc.write(password.toUtf8());
        proc.closeWriteChannel();
        proc.waitForFinished(std::chrono::milliseconds(2s).count());
        // Make a single string, the output of systemd-creds is multi-line and contains spaces.
        return proc.readAllStandardOutput().simplified();
    }();

    auto &&[cmd, args, extraProperties] = [&]() -> std::tuple<QString, QStringList, QStringList> {
        if (env.value(u"XDG_SESSION_TYPE"_s) == "x11"_L1) {
            auto args = QStringList{u"%1 \"%2\""_s.arg(QStringLiteral(SESSION_COMMAND), session.exec())};
            auto extraProperties = QStringList{
                // Output
                u"StandardInput=tty-fail"_s,
                u"StandardOutput=tty-fail"_s,
                u"StandardError=tty-fail"_s,
            };
            return {QStringLiteral(LIBEXEC_INSTALL_DIR "/plasmalogin-helper-start-x11user"), args, extraProperties};
        }
        if (env.value(u"XDG_SESSION_TYPE"_s) == "wayland"_L1) {
            return {QStringLiteral(WAYLAND_SESSION_COMMAND), QStringList{session.exec()}, {}};
        }
        Q_ASSERT("Unexpected XDG_SESSION_TYPE");
        return {};
    }();

    m_session = SessionBuilder() //
                    .environment(env)
                    .name(u"plasmalogin-session@tty%1.service"_s.arg(m_sessionTerminalId.tty()))
                    .properties(QStringList{
                                    u"User="_s + user,
                                    u"PAMName=plasmalogin"_s,
                                    u"SetCredential=%1:%2"_s.arg(credentialName, QString::fromUtf8(credential)),

                                    // TTY Configuration
                                    u"TTYPath=/dev/tty%1"_s.arg(QString::number(m_sessionTerminalId.tty())),
                                    u"TTYReset=yes"_s, // Reset tty before and after
                                    u"TTYVHangup=yes"_s, // Hangup prior clients
                                    u"TTYVTDisallocate=yes"_s, // Clear VT scrollback etc.

                                    // Utmp tracking. Nobody knows what these do exactly!
                                    u"UtmpIdentifier=tty%1"_s.arg(QString::number(m_sessionTerminalId.tty())),
                                    u"UtmpMode=user"_s,
                                }
                                + extraProperties)
                    .build(cmd, args, this);

    connect(m_session.get(), &RunnableSession::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        switch (exitStatus) {
        case QProcess::NormalExit:
            break;
        case QProcess::CrashExit:
            qWarning() << "Greeter crashed with exit code" << exitCode;
            break;
        }
        qWarning() << "User session startup finished with exit code" << exitCode;
        if (exitCode == 0) {
            QTimer::singleShot(5000, m_greeter, &Greeter::stop);
        }
    });

    m_auth->setUser(user);
    m_auth->setSession(session.exec());
    m_auth->insertEnvironment(env);
    m_auth->start();

    return true;
}

void Display::slotAuthenticationFinished(const QString &user, bool success)
{
    if (m_auth->autologin() && !success) {
        handleAutologinFailure();
        return;
    }

    if (success) {
        if (m_reuseSessionId.isNull()) {
            qDebug() << "Authentication for user" << user << "successful, starting session";
            Q_ASSERT(m_session);
            m_session->start();
        } else {
            qDebug() << "Authentication for user" << user << "successful, reusing session with ID" << m_reuseSessionId;
            seat()->unlockAndActivateSession(m_reuseSessionId);
        }

        if (m_socket) {
            emit loginSucceeded(m_socket);
        }
    } else {
        qDebug() << "Authentication for user" << user << "failed";

        if (m_socket) {
            emit loginFailed(m_socket);
        }
    }

    m_socket = nullptr;
}

void Display::slotAuthInfo(const QString &message, Auth::Info info)
{
    qWarning() << "Authentication information:" << info << message;

    if (!m_socket) {
        return;
    }

    m_socketServer->informationMessage(m_socket, message);
}

void Display::slotAuthError(const QString &message, Auth::Error error)
{
    qWarning() << "Authentication error:" << error << message;

    if (!m_socket) {
        return;
    }

    m_socketServer->informationMessage(m_socket, message);
    if (error == Auth::ERROR_AUTHENTICATION) {
        emit loginFailed(m_socket);
    }
}

void Display::slotHelperFinished(Auth::HelperExitStatus status)
{
    qInfo() << "Helper finished with status:" << status;
    // Don't restart greeter and display server unless plasmalogin-helper exited
    // with an internal error or the user session finished successfully,
    // we want to avoid greeter from restarting when an authentication
    // error happens (in this case we want to show the message from the
    // greeter
    // if (status != Auth::HELPER_AUTH_ERROR) {
    //     stop();
    // }
}

void Display::slotRequestChanged()
{
    if (m_auth->request()->prompts().length() == 1) {
        m_auth->request()->prompts()[0]->setResponse(qPrintable(m_passPhrase));
        m_auth->request()->done();
    } else if (m_auth->request()->prompts().length() == 2) {
        m_auth->request()->prompts()[0]->setResponse(qPrintable(m_auth->user()));
        m_auth->request()->prompts()[1]->setResponse(qPrintable(m_passPhrase));
        m_auth->request()->done();
    }
}
}

#include "moc_Display.cpp"
