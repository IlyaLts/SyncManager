/*
===============================================================================
    Copyright (C) 2022-2026 Ilya Lyakhovets

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
===============================================================================
*/

#include "CpuUsage.h"

#ifdef Q_OS_WIN
#include <processthreadsapi.h>
#else
#include <QFile>
#include <QCoreApplication>
#include <unistd.h>
#endif

/*
===================
CpuUsage::CpuUsage
===================
*/
CpuUsage::CpuUsage(QObject *parent) : QObject(parent)
{
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &CpuUsage::updateCpuUsage);

#ifdef Q_OS_WIN
    m_processHnd = GetCurrentProcess();

    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    m_processors = sysInfo.dwNumberOfProcessors;
#else
    m_processors = sysconf(_SC_NPROCESSORS_ONLN);
    m_pid = QCoreApplication::applicationPid();
#endif

    if (!m_processors)
        m_processors = 1;
}

/*
===================
CpuUsage::~CpuUsage
===================
*/
CpuUsage::~CpuUsage()
{
#ifdef Q_OS_WIN
    if (m_processHnd)
        CloseHandle(m_processHnd);
#endif
}

/*
===================
CpuUsage::startMonitoring
===================
*/
void CpuUsage::startMonitoring(int interval)
{
    m_timer->start(interval);

    GetProcessTimes(m_lastProcessKernelTime, m_lastProcessUserTime);
    GetSystemTimes(m_lastSystemIdleTime, m_lastSystemKernelTime, m_lastSystemUserTime);
}

/*
===================
CpuUsage::stopMonitoring
===================
*/
void CpuUsage::stopMonitoring()
{
    m_timer->stop();
}

/*
===================
CpuUsage::updateCpuUsage
===================
*/
void CpuUsage::updateCpuUsage()
{
    cpuTime_t currentProcessKernelTime;
    cpuTime_t currentProcessUserTime;
    cpuTime_t currentSystemIdleTime;
    cpuTime_t currentSystemKernelTime;
    cpuTime_t currentSystemUserTime;

    if (!GetProcessTimes(currentProcessKernelTime, currentProcessUserTime))
    {
        m_process = 0.0f;
        m_system = 0.0f;
        return;
    }

    if (!GetSystemTimes(currentSystemIdleTime, currentSystemKernelTime, currentSystemUserTime))
    {
        m_process = 0.0f;
        m_system = 0.0f;
        return;
    }

    float appCpuPercentage = 0.0f;
    float systemCpuPercentage = 0.0f;

    // Application CPU usage
    cpuTime_t processKernelTimeDelta = currentProcessKernelTime - m_lastProcessKernelTime;
    cpuTime_t processUserTimeDelta = currentProcessUserTime - m_lastProcessUserTime;
    cpuTime_t processTimeDelta = processKernelTimeDelta + processUserTimeDelta;

    // System CPU usage
    cpuTime_t systemIdleTimeDelta = currentSystemIdleTime - m_lastSystemIdleTime;
    cpuTime_t systemKernelTimeDelta = currentSystemKernelTime - m_lastSystemKernelTime;
    cpuTime_t systemUserTimeDelta = currentSystemUserTime - m_lastSystemUserTime;
    cpuTime_t systemNonIdleTimeDelta = systemKernelTimeDelta + systemUserTimeDelta;
    cpuTime_t systemTimeDelta = systemNonIdleTimeDelta + systemIdleTimeDelta;

    if (systemTimeDelta > 0)
    {
        appCpuPercentage = (static_cast<float>(processTimeDelta) / static_cast<float>(systemTimeDelta)) * 100.0f; // / processors;
        systemCpuPercentage = (static_cast<float>(systemNonIdleTimeDelta) / systemTimeDelta) * 100.0f;
    }

    m_process = appCpuPercentage;
    m_system = systemCpuPercentage;

    m_lastProcessKernelTime = currentProcessKernelTime;
    m_lastProcessUserTime = currentProcessUserTime;
    m_lastSystemIdleTime = currentSystemIdleTime;
    m_lastSystemKernelTime = currentSystemKernelTime;
    m_lastSystemUserTime = currentSystemUserTime;
}

/*
===================
CpuUsage::GetProcessTimes
===================
*/
bool CpuUsage::GetProcessTimes(cpuTime_t &kernelTime, cpuTime_t &userTime)
{
#ifdef Q_OS_WIN
    FILETIME creationFileTime;
    FILETIME exitFileTime;
    FILETIME kernelFileTime;
    FILETIME userFileTime;

    if (::GetProcessTimes(m_processHnd, &creationFileTime, &exitFileTime, &kernelFileTime, &userFileTime))
    {
        kernelTime = FileTimeToULONGLONG(kernelFileTime);
        userTime = FileTimeToULONGLONG(userFileTime);

        return true;
    }

    return false;
#else
    QString procStatPath = QString("/proc/%1/stat").arg(m_pid);
    QFile file(procStatPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    QTextStream in(&file);
    QString line = in.readLine();
    file.close();

    // The process name is in parentheses and can contain spaces, so we parse it separately
    int closeParen = line.lastIndexOf(')');
    QString statusString = line.mid(closeParen + 1).trimmed();

    QStringList xparts = statusString.split(" ", Qt::SkipEmptyParts);

    // The values we need are at specific positions after the process name
    // (14th and 15th fields, which are at index 11 and 12 of the status string list)
    if (xparts.size() < 15)
        return false;

    cpuTime_t utime = xparts[11].toULongLong();
    cpuTime_t stime = xparts[12].toULongLong();

    kernelTime = stime;
    userTime = utime;

    return true;
#endif
}

/*
===================
CpuUsage::GetSystemTimes
===================
*/
bool CpuUsage::GetSystemTimes(cpuTime_t &idleTime, cpuTime_t &kernelTime, cpuTime_t &userTime)
{
#ifdef Q_OS_WIN
    FILETIME idleFiletime;
    FILETIME kernelFileTime;
    FILETIME userFileTime;

    if (::GetSystemTimes(&idleFiletime, &kernelFileTime, &userFileTime))
    {
        idleTime = FileTimeToULONGLONG(idleFiletime);
        kernelTime = FileTimeToULONGLONG(kernelFileTime);
        userTime = FileTimeToULONGLONG(userFileTime);

        return true;
    }

    return false;
#else
    QFile file("/proc/stat");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    QTextStream in(&file);
    QString line = in.readLine();
    file.close();

    // The first line starts with "cpu" and contains the total CPU time
    QStringList parts = line.split(" ", Qt::SkipEmptyParts);
    if (parts.size() < 5)
        return false;

    cpuTime_t user = parts[1].toULongLong();
    cpuTime_t nice = parts[2].toULongLong();
    cpuTime_t system = parts[3].toULongLong();
    cpuTime_t idle = parts[4].toULongLong();

    idleTime = idle;
    kernelTime = system;
    userTime = user + nice;

    return true;
#endif
}

#ifdef Q_OS_WIN
/*
===================
CpuUsage::FileTimeToULONGLONG
===================
*/
ULONGLONG CpuUsage::FileTimeToULONGLONG(const FILETIME &ft)
{
    // FILETIME contains a 64-bit value representing the number of 100-nanosecond intervals since January 1, 1601 (UTC).
    return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}
#endif
