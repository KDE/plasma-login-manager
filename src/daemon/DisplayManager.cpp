/***************************************************************************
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

#include "DisplayManager.h"

#include "DaemonApp.h"
#include "SeatManager.h"

#include "displaymanageradaptor.h"
#include "seatadaptor.h"

#include <QDBusMessage>

#include <PolkitQt1/Authority>
#include <PolkitQt1/Subject>

const QString DISPLAYMANAGER_SERVICE = QStringLiteral("org.freedesktop.DisplayManager");
const QString DISPLAYMANAGER_PATH = QStringLiteral("/org/freedesktop/DisplayManager");
const QString DISPLAYMANAGER_SEAT_PATH = QStringLiteral("/org/freedesktop/DisplayManager/Seat");
const QString DISPLAYMANAGER_SESSION_PATH = QStringLiteral("/org/freedesktop/DisplayManager/Session");

namespace
{
// Asks polkit whether the sender of the D-Bus message may perform actionId. User interaction is
// not allowed, so that the daemon does not wait for an authentication agent.
bool isAuthorized(const QDBusMessage &message, const QString &actionId)
{
    auto *authority = PolkitQt1::Authority::instance();
    const auto result = authority->checkAuthorizationSync(actionId, PolkitQt1::SystemBusNameSubject(message.service()), PolkitQt1::Authority::None);

    if (authority->hasError()) {
        qWarning() << "Polkit authorization check for" << actionId << "failed:" << authority->errorDetails();
        // Further checks are refused until the error is cleared
        authority->clearError();
        return false;
    }

    return result == PolkitQt1::Authority::Yes;
}
}

namespace PLASMALOGIN
{
DisplayManager::DisplayManager(QObject *parent)
    : QObject(parent)
{
    // create adaptor
    new DisplayManagerAdaptor(this);

    // register object
    QDBusConnection connection = QDBusConnection::systemBus();
    if (!connection.registerService(DISPLAYMANAGER_SERVICE)) {
        qWarning() << "Failed to register" << DISPLAYMANAGER_SERVICE << "- another display manager may be running";
    }
    connection.registerObject(DISPLAYMANAGER_PATH, this);
}

QString DisplayManager::seatPath(const QString &seatName)
{
    return DISPLAYMANAGER_SEAT_PATH + seatName.mid(4);
}

QString DisplayManager::sessionPath(const QString &sessionName)
{
    return DISPLAYMANAGER_SESSION_PATH + sessionName.mid(7);
}

ObjectPathList DisplayManager::Seats() const
{
    ObjectPathList seats;

    for (DisplayManagerSeat *seat : m_seats) {
        seats << ObjectPath(seat->Path());
    }

    return seats;
}

ObjectPathList DisplayManager::Sessions([[maybe_unused]] DisplayManagerSeat *seat) const
{
    // No Session objects are registered on the bus, so there is nothing to list.
    return {};
}

void DisplayManager::AddSeat(const QString &name)
{
    // create seat object
    DisplayManagerSeat *seat = new DisplayManagerSeat(name, this);

    // add to the list
    m_seats << seat;

    // emit signal
    emit SeatAdded(ObjectPath(seat->Path()));
}

void DisplayManager::RemoveSeat(const QString &name)
{
    // find seat
    for (DisplayManagerSeat *seat : m_seats) {
        if (seat->Name() == name) {
            // remove from list
            m_seats.removeAll(seat);

            // get object path
            ObjectPath path = ObjectPath(seat->Path());

            // delete seat
            seat->deleteLater();

            // emit signal
            emit SeatRemoved(path);
        }
    }
}

DisplayManagerSeat::DisplayManagerSeat(const QString &name, QObject *parent)
    : QObject(parent)
    , m_name(name)
    , m_path(DISPLAYMANAGER_SEAT_PATH + name.mid(4))
{
    // create adaptor
    new SeatAdaptor(this);

    // register object
    QDBusConnection connection = QDBusConnection::systemBus();
    connection.registerService(DISPLAYMANAGER_SERVICE);
    connection.registerObject(m_path, this);
}

const QString &DisplayManagerSeat::Name() const
{
    return m_name;
}

const QString &DisplayManagerSeat::Path() const
{
    return m_path;
}

void DisplayManagerSeat::SwitchToGreeter()
{
    // Only D-Bus callers can be checked, refuse anything else
    if (!calledFromDBus()) {
        return;
    }

    if (!isAuthorized(message(), QStringLiteral("org.kde.plasmalogin.switch-to-greeter"))) {
        sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Not authorized to switch to the greeter"));
        return;
    }

    daemonApp->seatManager()->switchToGreeter(m_name);
}

ObjectPathList DisplayManagerSeat::Sessions()
{
    return daemonApp->displayManager()->Sessions(this);
}
}

#include "moc_DisplayManager.cpp"
