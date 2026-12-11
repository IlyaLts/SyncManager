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

#include "FileManager.h"
#include "Application.h"
#include "Common.h"
#include <QThread>
#include <QTemporaryFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QRandomGenerator>
#include "xxHash/xxh3.h"

#ifdef Q_OS_WIN
#include <fileapi.h>
#include <windows.h>

#define ATTRIBUTE_VALID_SET_FLAGS 0x000031a7
#else
#include <sys/stat.h>
#include <utime.h>
#include <sys/time.h>
#endif

// The 1 MB buffer is the smallest buffer that gives me the best performance on my machine.
// The previous 4096 bytes buffer did not provide the best performance at all.
// Further increasing the buffer to 50MB, 100MB, or even further, makes performance much slower.
constexpr qint64 bufferSize = 1024 * 1024;

/*
===================
FileManager::FileManager
===================
*/
FileManager::FileManager()
{
    connect(&m_diskUsageResetTimer, &QTimer::timeout, this, &FileManager::resetUsedDevices);
    m_diskUsageResetTimer.start(1000);
    loadSettings();
}

/*
===================
FileManager::~FileManager
===================
*/
FileManager::~FileManager()
{
    saveSettings();
    qDeleteAll(m_deviceReads);
}

/*
===================
FileManager::loadSettings
===================
*/
void FileManager::loadSettings()
{
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" + SETTINGS_FILENAME, QSettings::IniFormat);
    setMaxDiskTransferRate(settings.value("MaximumDiskUsage", 0).toULongLong());
}

/*
===================
FileManager::saveSettings
===================
*/
void FileManager::saveSettings() const
{
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" + SETTINGS_FILENAME, QSettings::IniFormat);
    settings.setValue("MaximumDiskUsage", maxDiskTransferRate());
}

/*
===================
FileManager::copyNative

Copy a file using a native Qt function that may use
a native OS-dependent function that can copy files faster.
Does not support disk usage limit or CPU throttling.
===================
*/
bool FileManager::copyNative(const QString &path, const QString &newPath)
{
    QFile from(path);

    if(!from.open(QFile::ReadOnly))
        return false;

    if (QFile(newPath).exists())
        return false;

    QString tempName = newPath + "." + TEMP_EXTENSION;

    if (!QFile::copy(path, tempName))
        return false;

    setModificationDate(tempName, from.fileTime(QFileDevice::FileModificationTime));
    return QFile::rename(tempName, newPath);
}

/*
===================
FileManager::copyDelta

Copies files or only data chunks that differ.
Supports disk usage limit or CPU throttling.
===================
*/
bool FileManager::copyDelta(const QString &path, const QString &newPath)
{
    QFile from(path);

    if(!from.open(QFile::ReadOnly))
        return false;

    QFile to(newPath);

    if (!to.open(QFile::ReadWrite))
        return false;

    qint64 readFrom;
    qint64 readTo;
    qint64 fromPos = 0;
    qint64 toPos = 0;
    QByteArray fromChunk(bufferSize, Qt::Uninitialized);
    QByteArray toChunk(bufferSize, Qt::Uninitialized);

    char *fromChunkData = fromChunk.data();
    char *toChunkData = toChunk.data();

    QAtomicInteger<quint64> *deviceReadFrom = FileManager::deviceRead(hash64(QStorageInfo(path).device()));
    QAtomicInteger<quint64> *deviceReadTo = FileManager::deviceRead(hash64(QStorageInfo(newPath).device()));

    while (!from.atEnd())
    {
        if (syncApp->syncManager()->quitting())
            return false;

        readFrom = from.read(fromChunkData, fromChunk.size());
        readTo = to.read(toChunkData, toChunk.size());

        if (readFrom <= 0)
            break;

        *deviceReadFrom += readFrom;
        *deviceReadTo += readTo;

        syncApp->throttleDown();
        throttleDown(deviceReadFrom);
        throttleDown(deviceReadTo);

        if (readFrom != readTo || memcmp(fromChunkData, toChunkData, bufferSize) != 0)
        {
            to.seek(fromPos);

            if (readFrom != to.write(fromChunkData, readFrom))
                return false;

            *deviceReadTo += readFrom;
            throttleDown(deviceReadTo);
        }

        fromPos += readFrom;
        toPos += readTo;
    }

    // Trims trailing data from the destination if the source file has less data
    if (from.size() != to.size())
        to.resize(from.size());

    to.setFileTime(from.fileTime(QFileDevice::FileModificationTime), QFileDevice::FileModificationTime);

    if (!to.setPermissions(from.permissions()))
        return false;

    return true;
}

/*
===================
FileManager::copyManual

Copy a file using a custom implementation that
supports disk usage limit or CPU throttling.
===================
*/
bool FileManager::copyManual(const QString &path, const QString &newPath)
{
    QFile from(path);

    if(!from.open(QFile::ReadOnly))
        return false;

    if (QFile(newPath).exists())
        return false;

    QString fileTemplate = QString("%1/.XXXXXX.") + TEMP_EXTENSION;
    QTemporaryFile tempFile(fileTemplate.arg(QFileInfo(newPath).path()));

    if (!tempFile.open())
    {
        tempFile.setFileTemplate(fileTemplate.arg(QDir::tempPath()));

        if (!tempFile.open())
            return false;
    }

    QAtomicInteger<quint64> *deviceReadFrom = FileManager::deviceRead(hash64(QStorageInfo(path).device()));
    QAtomicInteger<quint64> *deviceReadTo = FileManager::deviceRead(hash64(QStorageInfo(newPath).device()));
    QByteArray chunk(bufferSize, Qt::Uninitialized);
    char *chunkData = chunk.data();
    qint64 totalRead = 0;

    while (!from.atEnd())
    {
        if (syncApp->syncManager()->quitting())
            return false;

        qint64 read = from.read(chunkData, chunk.size());

        if (read <= 0)
            break;

        totalRead += read;
        *deviceReadFrom += read;

        syncApp->throttleDown();
        throttleDown(deviceReadFrom);

        if (read != tempFile.write(chunkData, read))
            return false;

        *deviceReadTo += read;
        throttleDown(deviceReadTo);
    }

    if (totalRead != from.size())
        return false;

    // It must be done before renaming, otherwise it won't work.
    tempFile.setFileTime(from.fileTime(QFileDevice::FileModificationTime), QFileDevice::FileModificationTime);

    if (!tempFile.rename(newPath))
        return false;

    if (!tempFile.setPermissions(from.permissions()))
        return false;

    tempFile.setAutoRemove(false);
    return true;
}

/*
===================
FileManager::moveToTrash
===================
*/
bool FileManager::moveToTrash(const QString &path)
{
    // Used to make sure that moveToTrash function really moved a file/folder
    // to the trash as it can return true even though it failed to do so
    QString pathInTrash;

    return QFile::moveToTrash(path, &pathInTrash) && !pathInTrash.isEmpty();
}

/*
===================
FileManager::remove
===================
*/
bool FileManager::remove(const QString &path)
{
    QFileInfo fileInfo(path);

    if (!fileInfo.exists())
        return true;

    if (fileInfo.isDir())
        return QDir(path).removeRecursively();
    else
        return QFile::remove(path);
}

/*
===================
FileManager::checksum64

Using QByteArray::data() tanks performance, so it is better to use a pointer to data instead.
===================
*/
std::optional<hash64_t> FileManager::checksum64(const QString &path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;

    XXH3_state_t *state = XXH3_createState();

    if (!state)
        return std::nullopt;

    if (XXH3_64bits_reset(state) == XXH_ERROR)
    {
        XXH3_freeState(state);
        return std::nullopt;
    }

    QAtomicInteger<quint64> *deviceRead = FileManager::deviceRead(hash64(QStorageInfo(path).device()));
    QByteArray buffer(bufferSize, Qt::Uninitialized);
    char *data = buffer.data();
    qint64 read;

    while (1)
    {
        read = file.read(data, bufferSize);

        *deviceRead += read;

        syncApp->throttleDown();
        throttleDown(deviceRead);

        if (read > 0)
        {
            if (XXH3_64bits_update(state, data, static_cast<size_t>(read)) == XXH_ERROR)
            {
                XXH3_freeState(state);
                return std::nullopt;
            }
        }
        else if (read == 0)
        {
            break;
        }
        else
        {
            XXH3_freeState(state);
            return std::nullopt;
        }
    }

    XXH64_hash_t hash = XXH3_64bits_digest(state);
    XXH3_freeState(state);

    return hash;
}

/*
===================
FileManager::compareBinary

My benchmarks show that this is up to about 20-30% faster than calculating a checksum.

Using QByteArray::data() tanks performance, so it is better to use a pointer to data instead.
===================
*/
bool FileManager::compareBinary(const QString first, const QString second)
{
    QFile firstFile(first);
    QFile secondFile(second);

    if (!firstFile.open(QIODevice::ReadOnly))
        return true;

    if (!secondFile.open(QIODevice::ReadOnly))
        return true;

    if (firstFile.size() != secondFile.size())
        return false;

    QByteArray firstBuffer(bufferSize, Qt::Uninitialized);
    QByteArray secondBuffer(bufferSize, Qt::Uninitialized);

    char *firstData = firstBuffer.data();
    char *secondData = secondBuffer.data();

    qint64 firstRead;
    qint64 secondRead;

    QAtomicInteger<quint64> *firstDeviceRead = FileManager::deviceRead(hash64(QStorageInfo(first).device()));
    QAtomicInteger<quint64> *secondDeviceRead = FileManager::deviceRead(hash64(QStorageInfo(second).device()));

    while (1)
    {
        firstRead = firstFile.read(firstData, bufferSize);
        secondRead = secondFile.read(secondData, bufferSize);

        *firstDeviceRead += firstRead;
        *secondDeviceRead += secondRead;

        syncApp->throttleDown();
        throttleDown(firstDeviceRead);
        throttleDown(secondDeviceRead);

        if (firstRead > 0 && secondRead > 0)
        {
            if (firstRead != secondRead)
                return false;

            if (std::memcmp(firstData, secondData, static_cast<size_t>(firstRead)) != 0)
                return false;
        }
        else
        {
            break;
        }
    }

    return true;
}

/*
===================
FileManager::compareBinary

My benchmarks show that this is up to about 20-30% faster than calculating a checksum.

Using unique_ptr gives me much slower performance in debug mode.
I haven't tested it in release, but it should be faster there.
Since I spend most of my time debugging, I need maximum performance here.
Therefore, it is better to just use raw pointers.

Also, it is worth mentioning that std::vector<...> gives me much lower access performance
than just using a raw array pointer. I bet that, in release, the access performance is the same
as with raw pointers. So, to match the access performance of compareBinary function for two files,
I had to do it the ugly way by simply using raw pointers.

There is probably a much better approach to this problem like using all of the above and
debug under profile mode, but I didn't have enough time to check this out.

Using QByteArray::data() tanks performance, so it is better to use a pointer to data instead.
===================
*/
bool FileManager::compareBinary(const QStringList &paths)
{
    bool result = true;
    QFile *files = nullptr;
    qint64 *reads = nullptr;
    char **data = nullptr;
    std::vector<QByteArray> buffers(paths.size(), QByteArray(bufferSize, Qt::Uninitialized));
    QAtomicInteger<quint64> **deviceReads = nullptr;

    if (paths.size() < 2)
        goto cleanup;

    files = new QFile[paths.size()];

    for (int i = 0; i < paths.size(); i++)
    {
        files[i].setFileName(paths[i]);

        if (!files[i].open(QIODevice::ReadOnly))
            goto cleanup;

        if (i > 0 && files[0].size() != files[i].size())
        {
            result = false;
            goto cleanup;
        }
    }

    data = new char *[paths.size()];
    reads = new qint64[paths.size()];
    deviceReads = new QAtomicInteger<quint64> *[paths.size()];

    for (int i = 0; i < paths.size(); i++)
    {
        data[i] = buffers[i].data();
        reads[i] = 0;
        deviceReads[i] = FileManager::deviceRead(hash64(QStorageInfo(paths[i]).device()));
    }

    while (1)
    {
        for (int i = 0; i < paths.size(); i++)
        {
            reads[i] = files[i].read(data[i], bufferSize);

            *deviceReads[i] += reads[i];
            throttleDown(deviceReads[i]);

            if (reads[i] > 0)
            {
                if (i > 0)
                {
                    if (reads[0] != reads[i])
                    {
                        result = false;
                        goto cleanup;
                    }

                    if (std::memcmp(data[0], data[i], static_cast<size_t>(reads[0])) != 0)
                    {
                        result = false;
                        goto cleanup;
                    }
                }
            }
            else
            {
                goto cleanup;
            }
        }

        syncApp->throttleDown();
    }

cleanup:

    if (files)
        delete[] files;

    if (reads)
        delete[] reads;

    if (data)
        delete[] data;

    if (deviceReads)
        delete[] deviceReads;

    return result;
}

/*
===================
FileManager::deviceRead
===================
*/
QAtomicInteger<quint64> *FileManager::deviceRead(hash64_t deviceHash)
{
    if (!m_deviceReads.contains(deviceHash))
        return m_deviceReads.insert(deviceHash, new QAtomicInteger<quint64>(0)).value();

    return m_deviceReads.value(deviceHash);
}

/*
===================
FileManager::getCurrentFileInfo

Gets the fileinfo with the current filepath on the disk

If we just use QFileInfo with our provided path, QFileInfo will return the filepath
with the same filepath case as the provided path, even though it actually differs on the disk.
So, this is a workaround for this, where we get the correct file path with proper case first,
and only then use it with QFileInfo.

The question is should we get the current filename instead of the whole file path.
If so, then we can get it using FILE_NAME_OPENED instead of FILE_NAME_NORMALIZED argument

Or use the following way:

WIN32_FIND_DATAW findData;

HANDLE hFind = FindFirstFileW(path.toStdWString().c_str(), &findData);
if (hFind == INVALID_HANDLE_VALUE)
    return QFileInfo(path);

FindClose(hFind);

QString filename(findData.cFileName);

===================
*/
QFileInfo FileManager::getCurrentFileInfo(const QString &path)
{
#ifdef Q_OS_WIN
    QVector<wchar_t> buffer(MAX_PATH);
    DWORD length;

    HANDLE handle = CreateFileW(path.toStdWString().c_str(),
                                0,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                NULL,
                                OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS,
                                NULL);

    if (handle == INVALID_HANDLE_VALUE)
        return QFileInfo(path);

    length = GetFinalPathNameByHandleW(handle, buffer.data(), MAX_PATH, FILE_NAME_NORMALIZED);

    // If the buffer is too small to contain the path, the return value is the size
    // of the buffer that is required to hold the path and the terminating null character
    if (length > MAX_PATH)
    {
        buffer.resize(length);
        length = GetFinalPathNameByHandleW(handle, buffer.data(), MAX_PATH, FILE_NAME_NORMALIZED);
    }

    if (handle != INVALID_HANDLE_VALUE)
        CloseHandle(handle);

    QString curPath = QString::fromWCharArray(buffer.data(), length);

    // Removes long path prefix
    if (curPath.startsWith("\\\\?\\"))
        curPath.remove(0, 4);

    return QFileInfo(curPath);
#else
    return QFileInfo(path);
#endif
}

/*
===================
FileManager::getAttributes
===================
*/
attributes_t FileManager::getAttributes(const QString &path)
{
#ifdef Q_OS_WIN
    return GetFileAttributesW(path.toStdWString().c_str()) & ATTRIBUTE_VALID_SET_FLAGS;
#else
    struct stat buf;
    stat(path.toLatin1(), &buf);
    return buf.st_mode;
#endif
}

/*
===================
FileManager::setAttribute
===================
*/
bool FileManager::setAttribute(const QString &path, attributes_t attributes)
{
#ifdef Q_OS_WIN
    return SetFileAttributesW(path.toStdWString().c_str(), attributes & ATTRIBUTE_VALID_SET_FLAGS);
#else
    return chmod(path.toLatin1(), attributes) == 0;
#endif
}

/*
===================
FileManager::setHiddenAttribute
===================
*/
void FileManager::setHiddenAttribute(const QString &path, bool hidden)
{
#ifdef Q_OS_WIN
    long attr = GetFileAttributesW(path.toStdWString().c_str());
    SetFileAttributesW(path.toStdWString().c_str(), hidden ? attr | FILE_ATTRIBUTE_HIDDEN : attr & ~FILE_ATTRIBUTE_HIDDEN);
#else
    Q_UNUSED(path)
    Q_UNUSED(hidden)
#endif
}

/*
===================
FileManager::setModificationDate

Sets the modification date with a precision of 1 millisecond, which is the maximum precision of QDateTime
===================
*/
bool FileManager::setModificationDate(const QString &path, const QDateTime &dateTime)
{
#if 1
    QFile file(path);
    if (!file.open(QFile::Append))
        return false;

    if (!file.setFileTime(dateTime, QFileDevice::FileModificationTime))
        return false;

    file.close();
    return true;
#else
    struct stat statbuf;
    timeval times[2];

    if (stat(path.toStdString().c_str(), &statbuf) == -1)
        return;

    // New access time:
    times[0].tv_sec = statbuf.st_atime;
    times[0].tv_usec = 0;

    // New modification time:
    times[1].tv_sec = dateTime.toSecsSinceEpoch();
    times[1].tv_usec = dateTime.toMSecsSinceEpoch() % dateTime.toSecsSinceEpoch() * 1000;

    utimes(path.toStdString().c_str(), reinterpret_cast<struct timeval *>(&times));
#endif
}

/*
===================
FileManager::isSystem
===================
*/
bool FileManager::isSystem(const QString &path)
{
#ifdef Q_OS_WIN
    DWORD attr = GetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()));

    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_SYSTEM))
        return true;
#else
#endif

    return false;
}

/*
===================
FileManager::caseSensitive

Updates whether the path is case-sensitive or not
===================
*/
std::optional<bool> FileManager::caseSensitive(const QString &path)
{
    QDir dir(path);

    if (!dir.exists())
        return std::nullopt;

    QString uniqueFilename;
    QString letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    int numberOfLetters = letters.length();

    for (int i = 0; i < 10; ++i)
        uniqueFilename.append(letters.at(QRandomGenerator::global()->bounded(numberOfLetters)));

    uniqueFilename.append(".tmp");

    QString lowerCaseFilename = uniqueFilename.toLower();
    QString upperCaseFilename = uniqueFilename.toUpper();
    QString fullPath = dir.absoluteFilePath(uniqueFilename);

    QFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly))
        return std::nullopt;

    file.close();

    if (uniqueFilename != lowerCaseFilename)
        if (QFile::exists(dir.absoluteFilePath(lowerCaseFilename)))
            return false;

    if (uniqueFilename != upperCaseFilename)
        if (QFile::exists(dir.absoluteFilePath(upperCaseFilename)))
            return false;

    syncApp->fileManager()->remove(fullPath);
    return true;
}

/*
===================
FileManager::throttleDown

Disk usage throttling
===================
*/
void FileManager::throttleDown(QAtomicInteger<quint64> *read)
{
    while (m_maxDiskTransferRate && *read >= m_maxDiskTransferRate && !syncApp->syncManager()->quitting())
    {
        int sleep = diskUsageResetRemainingTime();

        if (sleep < 0)
            sleep = 0;

        QThread::msleep(sleep);
    }
}

/*
===================
FileManager::resetUsedDevices
===================
*/
void FileManager::resetUsedDevices()
{
    for (auto &device : m_deviceReads)
        *device = 0;
}
