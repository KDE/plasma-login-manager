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

#ifndef PLASMALOGIN_DISPLAYMANAGER_H
#define PLASMALOGIN_DISPLAYMANAGER_H

#include <QObject>

#include <QDBusContext>
#include <QDBusObjectPath>
#include <QList>

namespace PLASMALOGIN
{
class DisplayManagerSeat;

typedef QDBusObjectPath ObjectPath;
typedef QList<QDBusObjectPath> ObjectPathList;

/***************************************************************************
 * org.freedesktop.DisplayManager
 **************************************************************************/
class DisplayManager : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(DisplayManager)
    Q_PROPERTY(QList<QDBusObjectPath> Seats READ Seats CONSTANT)
    Q_PROPERTY(QList<QDBusObjectPath> Sessions READ Sessions CONSTANT)
public:
    DisplayManager(QObject *parent = 0);

    QString seatPath(const QString &seatName);
    QString sessionPath(const QString &sessionName);

    ObjectPathList Seats() const;
    ObjectPathList Sessions(DisplayManagerSeat *seat = nullptr) const;

public slots:
    void AddSeat(const QString &name);
    void RemoveSeat(const QString &name);

signals:
    void SeatAdded(ObjectPath seat);
    void SeatRemoved(ObjectPath seat);
    void SessionAdded(ObjectPath session);
    void SessionRemoved(ObjectPath session);

private:
    QList<DisplayManagerSeat *> m_seats;
};

/***************************************************************************
 * org.freedesktop.DisplayManager.Seat
 **************************************************************************/
class DisplayManagerSeat : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_DISABLE_COPY(DisplayManagerSeat)
    Q_PROPERTY(bool CanSwitch READ CanSwitch CONSTANT)
    Q_PROPERTY(bool HasGuestAccount READ HasGuestAccount CONSTANT)
    Q_PROPERTY(QList<QDBusObjectPath> Sessions READ Sessions CONSTANT)
public:
    DisplayManagerSeat(const QString &name, QObject *parent = 0);

    const QString &Name() const;
    const QString &Path() const;

    void SwitchToGreeter();

    bool CanSwitch()
    {
        return true;
    }
    bool HasGuestAccount()
    {
        return false;
    }
    ObjectPathList Sessions();

private:
    QString m_name;
    QString m_path;
};
}

#endif // PLASMALOGIN_DISPLAYMANAGER_H
