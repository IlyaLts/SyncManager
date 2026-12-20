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

#include "Application.h"
#include "SyncManager.h"
#include "FileManager.h"
#include "SyncProfile.h"
#include "SyncFolder.h"
#include "ProfileMenu.h"
#include <QMutex>
#include <QStandardPaths>
#include <QModelIndex>
#include <QSettings>
#include <QThread>
#include <QTemporaryFile>
#include <QDirIterator>

constexpr quint64 syncMinDelay = 1000;

/*
===================
SyncProfile::SyncProfile
===================
*/
SyncProfile::SyncProfile(const QString &name, const QModelIndex &index)
{
    this->m_index = index;
    this->m_name = name;
    m_versioningFolder = "[Deletions]";
    m_versioningPattern = "yyyy_M_d_h_m_s_z";

    m_syncTimer.setSingleShot(true);
    m_syncTimer.setTimerType(Qt::VeryCoarseTimer);

    m_autosave = false;
    loadSettings();
    m_autosave = true;
}

/*
===================
SyncProfile::~SyncProfile
===================
*/
SyncProfile::~SyncProfile()
{
    if (!m_toBeRemoved)
        saveSettings();
}

/*
===================
SyncProfile::loadSettings
===================
*/
void SyncProfile::loadSettings()
{
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" + SETTINGS_FILENAME, QSettings::IniFormat);
    QString keyName(m_name + QLatin1String("_profile/"));

    setSyncingMode(static_cast<SyncingMode>(settings.value(keyName + "SyncingMode", Manual).toInt()));
    setSyncTimeMultiplier(settings.value(keyName + "SyncTimeMultiplier", 1).toUInt());
    setSyncIntervalFixed(settings.value(keyName + "FixedSyncTime", defaultFixedInterval).toULongLong());
    setDetectMovedFiles(settings.value(keyName + "DetectMovedFiles", true).toBool());
    setDeltaCopying(settings.value(keyName + "DeltaCopying", false).toBool());
    setComparison(static_cast<Comparison>(settings.value(keyName + "Comparison", NoComparison).toInt()));
    setDeletionMode(static_cast<DeletionMode>(settings.value(keyName + "DeletionMode", Versioning).toInt()));
    setVersioningFormat(static_cast<VersioningFormat>(settings.value(keyName + "VersioningFormat", FolderTimestamp).toInt()));
    setVersioningLocation(static_cast<VersioningLocation>(settings.value(keyName + "VersioningLocation", LocallyNextToFolder).toInt()));
    setVersioningPath(settings.value(keyName + "VersioningPath", "").toString());
    setDatabaseLocation(static_cast<DatabaseLocation>(settings.value(keyName + "DatabaseLocation", Decentralized).toInt()));
    setConflictResolution(static_cast<ConflictResolution>(settings.value(keyName + "ConflictResolution", Automatically).toInt()));
    setIgnoreSystemFiles(settings.value(keyName + "IgnoreSystemFiles", true).toBool());
    setIgnoreHiddenFiles(settings.value(keyName + "IgnoreHiddenFiles", false).toBool());
    setIgnoreEmptyFolders(settings.value(keyName + "IgnoreEmptyFolders", false).toBool());
    setFileMinSize(settings.value(keyName + "FileMinSize", 0).toULongLong());
    setFileMaxSize(settings.value(keyName + "FileMaxSize", 0).toULongLong());
    setMovedFileMinSize(settings.value(keyName + "MovedFileMinSize", defaultMovedFilesMinSize).toULongLong());
    setDeltaCopyingMinSize(settings.value(keyName + "DeltaCopyingMinSize", defaultDeltaCopyingMinSize).toULongLong());
    setIncludeList(settings.value(keyName + "IncludeList").toStringList());
    setExcludeList(settings.value(keyName + "ExcludeList").toStringList());
    setVersioningFolder(settings.value(keyName + "VersionFolder", "[Deletions]").toString());
    setVersioningPattern(settings.value(keyName + "VersionPattern", "yyyy_M_d_h_m_s_z").toString());

    m_lastSyncDate = settings.value(keyName + "LastSyncDate").toDateTime();
    m_paused = settings.value(keyName + "Paused", false).toBool();
    m_syncTime = settings.value(keyName + "SyncTime", 0).toULongLong();

    updateNextSyncingTime();
    updateTimer();
}

/*
===================
SyncProfile::saveSettings
===================
*/
void SyncProfile::saveSettings() const
{
    if (!syncApp->initiated() || !m_autosave)
        return;

    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" + SETTINGS_FILENAME, QSettings::IniFormat);
    QString profileKey(m_name + QLatin1String("_profile/"));

    settings.setValue(profileKey + "SyncingMode", syncingMode());
    settings.setValue(profileKey + "SyncTimeMultiplier", syncTimeMultiplier());
    settings.setValue(profileKey + "FixedSyncTime", syncIntervalFixed());
    settings.setValue(profileKey + "DetectMovedFiles", detectMovedFiles());
    settings.setValue(profileKey + "DeltaCopying", deltaCopying());
    settings.setValue(profileKey + "Comparison", comparison());
    settings.setValue(profileKey + "DeletionMode", deletionMode());
    settings.setValue(profileKey + "VersioningFormat", versioningFormat());
    settings.setValue(profileKey + "VersioningLocation", versioningLocation());
    settings.setValue(profileKey + "VersioningPath", versioningPath());
    settings.setValue(profileKey + "DatabaseLocation", databaseLocation());
    settings.setValue(profileKey + "ConflictResolution", conflictResolution());
    settings.setValue(profileKey + "IgnoreSystemFiles", ignoreSystemFiles());
    settings.setValue(profileKey + "IgnoreHiddenFiles", ignoreHiddenFiles());
    settings.setValue(profileKey + "IgnoreEmptyFolders", ignoreEmptyFolders());
    settings.setValue(profileKey + "FileMinSize", fileMinSize());
    settings.setValue(profileKey + "FileMaxSize", fileMaxSize());
    settings.setValue(profileKey + "MovedFileMinSize", movedFileMinSize());
    settings.setValue(profileKey + "DeltaCopyingMinSize", deltaCopyingMinSize());
    settings.setValue(profileKey + "IncludeList", includeList());
    settings.setValue(profileKey + "ExcludeList", excludeList());
    settings.setValue(profileKey + "VersionFolder", versioningFolder());
    settings.setValue(profileKey + "VersionPattern", versioningPattern());

    settings.setValue(profileKey + QLatin1String("LastSyncDate"), m_lastSyncDate);
    settings.setValue(profileKey + QLatin1String("Paused"), m_paused);
    settings.setValue(profileKey + QLatin1String("SyncTime"), m_syncTime);

    for (const auto &folder : folders())
        folder.saveSettings();
}

/*
===================
SyncProfile::removeSettings
===================
*/
void SyncProfile::removeSettings() const
{
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/" + SETTINGS_FILENAME, QSettings::IniFormat);
    settings.remove(m_name + QLatin1String("_profile/"));
}

/*
===================
SyncProfile::setSyncingMode
===================
*/
void SyncProfile::setSyncingMode(SyncingMode mode)
{
    if (mode < Manual || mode > AutomaticFixed)
        mode = AutomaticAdaptive;

    m_syncingMode = mode;

    if (mode == SyncProfile::Manual)
    {
        m_syncTimer.stop();
    }
    // Otherwise, automatic
    else
    {
        updateNextSyncingTime();
        updateTimer();
    }

    emit syncingModeChanged();
    emit syncingTimeChanged();
    saveSettings();
}

/*
===================
SyncProfile::setSyncTimeMultiplier
===================
*/
void SyncProfile::setSyncTimeMultiplier(quint32 multiplier)
{
    m_syncTimeMultiplier = qMax(1U, multiplier);
    updateNextSyncingTime();
    updateTimer();
    emit syncingTimeChanged();
    saveSettings();
}

/*
===================
SyncProfile::setSyncIntervalFixed
===================
*/
void SyncProfile::setSyncIntervalFixed(quint64 interval)
{
    m_syncIntervalFixed = interval;
    saveSettings();
}

/*
===================
SyncProfile::setDetectMovedFiles
===================
*/
void SyncProfile::setDetectMovedFiles(bool enable)
{
    m_detectMovedFiles = enable;
    saveSettings();
}

/*
===================
SyncProfile::setDeltaCopying
===================
*/
void SyncProfile::setDeltaCopying(bool enable)
{
    m_deltaCopying = enable;
    saveSettings();
}

/*
===================
SyncProfile::setDeletionMode
===================
*/
void SyncProfile::setDeletionMode(DeletionMode mode)
{
    if (mode < MoveToTrash || mode > DeletePermanently)
        mode = MoveToTrash;

    m_deletionMode = mode;
    saveSettings();
}

/*
===================
SyncProfile::setDatabaseLocation
===================
*/
void SyncProfile::setDatabaseLocation(SyncProfile::DatabaseLocation location)
{
    if (location < Locally || location > Decentralized)
        location = Decentralized;

    m_databaseLocation = location;
    saveSettings();
}

/*
===================
SyncProfile::setVersioningFormat
===================
*/
void SyncProfile::setVersioningFormat(VersioningFormat format)
{
    if (format < FileTimestampBefore || format > LastVersion)
        format = FileTimestampAfter;

    m_versioningFormat = format;
    saveSettings();
}

/*
===================
SyncProfile::setVersioningLocation
===================
*/
void SyncProfile::setVersioningLocation(VersioningLocation location)
{
    if (location < LocallyNextToFolder || location > CustomLocation)
        location = LocallyNextToFolder;

    m_versioningLocation = location;
    saveSettings();
}

/*
===================
SyncProfile::setConflictResolution
===================
*/
void SyncProfile::setConflictResolution(ConflictResolution mode)
{
    if (mode < Automatically || mode > RenameBoth)
        mode = Automatically;

    m_conflictResolution = mode;
    saveSettings();
}

/*
===================
SyncProfile::setVersioningPath
===================
*/
void SyncProfile::setVersioningPath(const QString &path)
{
    m_versioningPath = path;
    saveSettings();
}

/*
===================
SyncProfile::setVersioningFolder
===================
*/
void SyncProfile::setVersioningFolder(const QString &name)
{
    m_versioningFolder = name;
    saveSettings();
}

/*
===================
SyncProfile::setVersioningPattern
===================
*/
void SyncProfile::setVersioningPattern(const QString &pattern)
{
    m_versioningPattern = pattern;
    saveSettings();
}

/*
===================
SyncProfile::setFileMinSize
===================
*/
void SyncProfile::setFileMinSize(quint64 size)
{
    m_fileMinSize = size;
    saveSettings();
}

/*
===================
SyncProfile::setFileMaxSize
===================
*/
void SyncProfile::setFileMaxSize(quint64 size)
{
    m_fileMaxSize = size;
    saveSettings();
}

/*
===================
SyncProfile::setMovedFileMinSize
===================
*/
void SyncProfile::setMovedFileMinSize(quint64 size)
{
    m_movedFileMinSize = size;
    saveSettings();
}

/*
===================
SyncProfile::setDeltaCopyingMinSize
===================
*/
void SyncProfile::setDeltaCopyingMinSize(quint64 size)
{
    m_deltaCopyingMinSize = size;
    saveSettings();
}

/*
===================
SyncProfile::setIncludeList
===================
*/
void SyncProfile::setIncludeList(const QStringList &list)
{
    m_includeList = list;
    saveSettings();
}

/*
===================
SyncProfile::setExcludeList
===================
*/
void SyncProfile::setExcludeList(const QStringList &list)
{
    m_excludeList = list;
    saveSettings();
}

/*
===================
SyncProfile::setPaused
===================
*/
void SyncProfile::setPaused(bool paused)
{
    m_paused = paused;

    for (auto &folder : folders())
        folder.setPaused(paused);

    if (paused)
        m_syncTimer.stop();
    else
        updateTimer();
}

/*
===================
SyncProfile::setIgnoreSystemFiles
===================
*/
void SyncProfile::setIgnoreSystemFiles(bool enable)
{
    m_ignoreSystemFiles = enable;
    saveSettings();
}

/*
===================
SyncProfile::setIgnoreHiddenFiles
===================
*/
void SyncProfile::setIgnoreHiddenFiles(bool enable)
{
    m_ignoreHiddenFiles = enable;
    saveSettings();
}

/*
===================
SyncProfile::setIgnoreEmptyFolders
===================
*/
void SyncProfile::setIgnoreEmptyFolders(bool enable)
{
    m_ignoreEmptyFolders = enable;
    saveSettings();
}

/*
===================
SyncProfile::remove
===================
*/
void SyncProfile::remove()
{
    setPaused(true);

    m_toBeRemoved = true;
    removeSettings();

    for (auto &folder : folders())
        folder.remove();
}

/*
===================
SyncProfile::updateTimer
===================
*/
void SyncProfile::updateTimer()
{
    using namespace std;
    using namespace std::chrono;

    if (!isAutomatic())
        return;

    QDateTime dateToSync(m_lastSyncDate);

    if (syncingMode() == AutomaticAdaptive)
        dateToSync = dateToSync.addMSecs(m_syncEvery);
    else if (syncingMode() == AutomaticFixed)
        dateToSync = dateToSync.addMSecs(syncIntervalFixed());

    quint64 syncTime = 0;

    if (dateToSync >= QDateTime::currentDateTime())
        syncTime = QDateTime::currentDateTime().msecsTo(dateToSync);

    if (!isActive())
        syncTime = qMax(syncTime, syncMinDelay);

    bool profileActive = m_syncTimer.isActive();
    bool startTimer = false;

    if (!syncApp->syncManager()->busy() && profileActive)
        startTimer = true;

    if (!profileActive || (duration<qint64, milli>(syncTime) < m_syncTimer.remainingTime()))
        startTimer = true;

    if (startTimer)
    {
        quint64 interval = qMin(syncTime, SyncManager::maxInterval());

        m_syncTimer.setInterval(duration_cast<duration<qint64, nano>>(duration<quint64, milli>(interval)));
        QMetaObject::invokeMethod(&m_syncTimer, &QChronoTimer::start, Qt::QueuedConnection);
    }
}

/*
===================
SyncProfile::updateNextSyncingTime
===================
*/
void SyncProfile::updateNextSyncingTime()
{
    quint64 time = 0;

    if (syncingMode() == AutomaticAdaptive)
    {
        time = m_syncTime;

        // Multiplies sync time by 2
        for (quint32 i = 0; i < syncTimeMultiplier() - 1; i++)
        {
            quint64 maxInterval = SyncManager::maxInterval();
            time <<= 1;

            // If exceeds the maximum value of an qint64
            if (time > maxInterval)
            {
                time = maxInterval;
                break;
            }
        }
    }
    else if (syncingMode() == AutomaticFixed)
    {
        time = syncIntervalFixed();
    }

    m_syncEvery = qMax(time, syncMinDelay);
}

/*
===================
SyncProfile::updatePausedState
===================
*/
void SyncProfile::updatePausedState()
{
    int unpausedFolders = 0;

    for (auto &folder : folders())
        if (!folder.paused())
            unpausedFolders++;

    m_paused = folders().size() >= 1 && !unpausedFolders;

    if (m_paused)
        m_syncTimer.stop();
    else
        updateTimer();
}

/*
===================
SyncProfile::resetLocks

Used for resetting file locks at the end of synchronization
for files that were moved or renamed. There might be a better way
to do that, but I couldn't figure it out for now.
===================
*/
void SyncProfile::resetLocks()
{
    QSet<hash64_t> fileHashes;
    QSet<hash64_t> folderHashes;

    for (auto &folder : folders())
    {
        for (FileMoveList::const_iterator it = folder.filesToMove().begin(); it != folder.filesToMove().end(); ++it)
        {
            fileHashes.insert(hash64(it.value().fromPath));
            fileHashes.insert(it.key().data);
        }

        for (FolderRenameList::const_iterator it = folder.foldersToRename().begin(); it != folder.foldersToRename().end(); ++it)
        {
            folderHashes.insert(it.key().data);
            folderHashes.insert(hash64(it.value().toPath));
        }
    }

    for (auto &folder : m_folders)
    {
        bool databaseChanged = false;

        for (Files::iterator fileIt = folder.files().begin(); fileIt != folder.files().end(); ++fileIt)
        {
            if (!fileIt->lockedFully())
                continue;

            if (fileIt->file() && fileHashes.contains(fileIt.key().data))
                continue;

            if (fileIt->folder() && folderHashes.contains(fileIt.key().data))
                continue;

            fileIt->unlock();
            databaseChanged = true;
        }

        if (databaseChanged)
            folder.setDatabaseDirty();
    }
}

/*
===================
SyncProfile::resetChecksumFlags
===================
*/
void SyncProfile::resetChecksumFlags()
{
    if (comparison() != ChecksumComparison)
        return;

    auto folderIt = m_folders.begin();

    while (folderIt != m_folders.end() && !folderIt->active())
        ++folderIt;

    if (folderIt == m_folders.end())
        return;

    for (auto fileIt = folderIt->files().begin(); fileIt != folderIt->files().end(); ++fileIt)
    {
        const auto checksum = folderIt->fileChecksums().constFind(fileIt.key());

        if (checksum == folderIt->fileChecksums().cend())
            continue;

        bool reset = true;

        for (auto otherFolderIt = std::next(m_folders.begin()); otherFolderIt != m_folders.end(); ++otherFolderIt)
        {
            if (!otherFolderIt->active())
                continue;

            auto otherFileIt = otherFolderIt->files().find(fileIt.key());

            if (otherFileIt == otherFolderIt->files().end())
            {
                reset = false;
                break;
            }

            const auto otherChecksum = otherFolderIt->fileChecksums().constFind(otherFileIt.key());

            if (otherChecksum == otherFolderIt->fileChecksums().cend())
            {
                reset = false;
                break;
            }

            if (*checksum != *otherChecksum)
            {
                reset = false;
                break;
            }
        }

        if (reset)
        {
            fileIt->setChecksumUpdated(false);

            for (auto otherFolderIt = std::next(m_folders.begin()); otherFolderIt != m_folders.end(); ++otherFolderIt)
            {
                if (!otherFolderIt->active())
                    continue;

                auto otherFileIt = otherFolderIt->files().find(fileIt.key());
                otherFileIt->setChecksumUpdated(false);
            }
        }
    }
}

/*
===================
SyncProfile::checkForChanges
===================
*/
void SyncProfile::checkForChanges()
{
    if (!isActive())
        return;

    checkForRenamedFolders();

    if (detectMovedFiles())
        checkForMovedFiles();

    checkForAddedFiles();
    checkForRemovedFiles();

    if (comparison() == ChecksumComparison)
        checkChecksumDifferences();
    else if (comparison() == BinaryComparison)
        checkBinaryDifferences();

    for (auto &folder : folders())
        folder.checkForConflictedFiles();

    for (auto &folder : folders())
    {
        if (folder.conflictedFilesToRenameSize() || folder.foldersToRenameSize() || folder.filesToMoveSize() ||
            folder.foldersToCreateSize() || folder.filesToCopySize() || folder.foldersToRemoveSize() || folder.filesToRemoveSize())
        {
            folder.setDatabaseDirty();
        }
    }
}

/*
===================
SyncProfile::syncChanges
===================
*/
void SyncProfile::syncChanges()
{
    synchronizeFileAttributes();

    for (auto &folder : folders())
    {
        if (!folder.active())
            continue;

        folder.renameConflictedFiles();
    }

    for (auto &folder : folders())
    {
        if (!folder.active())
            continue;

        if (deletionMode() == SyncProfile::Versioning)
            folder.updateVersioningPath();

        folder.renameFolders();
        folder.moveFiles();

        // In case we add a timestamp to files or keep the last version in the versioning folder,
        // we need to remove the files first. This is mostly because we can't move or delete a folder first
        // if it contains files and already eaxists in the versioning folder. As a result, at the end of synchronization,
        // we still have that empty folder remaining. Also, in case if we use file timestamp format
        // we want to avoid adding timestamps to each file individually after placing the parent folder
        // in the versioning folder, as it would impact performance.
        if (deletionMode() == SyncProfile::Versioning && versioningFormat() != SyncProfile::FolderTimestamp)
        {
            folder.removeFiles();
            folder.removeFolders();
        }
        else
        {
            folder.removeFolders();
            folder.removeFiles();
        }

        folder.createFolders();
        folder.copyFiles();

        // We don't want files in mirroring folders that don't exist in other folders
        if (folder.mirroring())
            folder.cleanup();

        folder.updateFolderModifiedDates();
    }
}

/*
===================
SyncProfile::copyFile

If the maximum disk transfer rate is set, then the custom implementation is used,
which allows control of the disk transfer rate. Currently, it is ~5% slower than QFile::copy.

Otherwise, we use QFile::copy, which has two implementations inside: a native one and a custom one.
It first tries to copy a file using the native, platform-dependent function. If that fails,
it then tries to copy the file using the custom implementation, which reads from the file and
writes to a new file with a new name using a buffer of 4096 bytes. If the custom implementation
is used, it does not copy the modified date, and we need to account for that. However, if we copy read-only files,
we cannot change their modification date after copying. Therefore, we will need a workaround to achieve this,
or avoid using QFile::copy altogether.
===================
*/
bool SyncProfile::copyFile(const QString &fileName, const QString &newName)
{
    if (!syncApp->fileManager()->maxDiskTransferRate() && (!deltaCopying() || static_cast<quint64>(QFileInfo(newName).size()) < deltaCopyingMinSize()))
    {
        return syncApp->fileManager()->copyNative(fileName, newName);
    }
    else
    {
        if (deltaCopying() && static_cast<quint64>(QFileInfo(newName).size()) >= deltaCopyingMinSize() && QFile::exists(newName))
            return syncApp->fileManager()->copyDelta(fileName, newName);
        else
            return syncApp->fileManager()->copyManual(fileName, newName);
    }
}

/*
===================
SyncProfile::addFilePath
===================
*/
void SyncProfile::addFilePath(hash64_t hash, const QByteArray &path)
{
    QMutexLocker locker(&m_filePathsMutex);

    if (!m_filePaths.contains(SyncHash(hash)))
    {
        auto it = m_filePaths.emplace(SyncHash(hash), path);
        it->squeeze();
    }
}

/*
===================
SyncProfile::getFilePath
===================
*/
QByteArray SyncProfile::getFilePath(SyncHash hash) const
{
    QMutexLocker locker(&m_filePathsMutex);
    return m_filePaths.value(hash);
}

/*
===================
SyncProfile::hasFilePath
===================
*/
bool SyncProfile::hasFilePath(SyncHash hash) const
{
    QMutexLocker locker(&m_filePathsMutex);
    return m_filePaths.contains(hash);
}

/*
===================
SyncProfile::clearFilePaths
===================
*/
void SyncProfile::clearFilePaths()
{
    QMutexLocker locker(&m_filePathsMutex);
    m_filePaths.clear();
}

/*
===================
SyncProfile::removeUnneededFilePath

Used for memory optimization during synchronization.

When scanning folders for files, we load all file data into memory,
which can consume a large amount of memory. Therefore, if we know that
certain files have not changed their modified data or attributes, we can unload
their data from memory earlier. This can reduce memory consumption by as much as 50%.
===================
*/
void SyncProfile::removeUnneededFilePath(hash64_t hash)
{
    std::optional<QDateTime> dateTime;
    std::optional<quint64> size;
    std::optional<hash64_t> checksum;

    for (auto &folder : folders())
    {
        const auto fileIt = folder.files().constFind(hash);

        if (fileIt == folder.files().cend())
            return;

        if (!fileIt->scanned() || !fileIt->exists())
            return;

        if (fileIt->updated() || fileIt->attributesUpdated())
            return;

        if (fileIt->newlyAdded() || fileIt->checksumUpdated())
            return;

        if (fileIt->conflicted() || fileIt->corrupted())
            return;

        if (dateTime && dateTime != fileIt->modifiedDate)
            return;
        else
            dateTime = fileIt->modifiedDate;

        if (size && size != fileIt->size)
            return;
        else
            size = fileIt->size;

        if (fileIt->file() && comparison() == ChecksumComparison)
        {
            const auto otherChecksumIt = folder.fileChecksums().constFind(hash);

            if (otherChecksumIt != folder.fileChecksums().cend())
            {
                if (checksum)
                {
                    if (checksum != *otherChecksumIt)
                        return;
                }
                else
                {
                    checksum = *otherChecksumIt;
                }
            }
        }
    }

    QMutexLocker locker(&m_filePathsMutex);
    m_filePaths.remove(hash);

    // I don't know exactly what squeeze() does internally,
    // but calling it repeatedly significantly impacts performance.
    // So, since QHash capacity is always doubled, we should just check
    // if we really need to squeeze it. That, itself, brings performance back.
    // Also, the minimum capacity for QHash is 64 bytes.
    if (m_filePaths.size() < m_filePaths.capacity() / 2 && m_filePaths.size() > 64)
        m_filePaths.squeeze();
}

/*
===================
SyncProfile::checkChecksums
===================
*/
bool SyncProfile::checkChecksums(const SyncFolder &first, hash64_t firstHash, const SyncFolder &second, hash64_t secondHash) const
{
    if (comparison() == ChecksumComparison)
    {
        const auto firstIt = first.fileChecksums().constFind(SyncHash(firstHash));
        const auto secondIt = second.fileChecksums().constFind(SyncHash(secondHash));

        if (firstIt == first.fileChecksums().cend() || secondIt == second.fileChecksums().cend())
            return true;

        if (*firstIt != *secondIt)
            return false;
    }

    return true;
}

/*
===================
SyncProfile::active
===================
*/
bool SyncProfile::isActive() const
{
    int activeFolders = 0;

    for (const auto &folder : folders())
        if (folder.active())
            activeFolders++;

    return !m_paused && !m_toBeRemoved && activeFolders >= 2;
}

/*
===================
SyncProfile::isAutomatic
===================
*/
bool SyncProfile::isAutomatic() const
{
    return m_syncingMode == AutomaticAdaptive || m_syncingMode == AutomaticFixed;
}

/*
===================
SyncProfile::isTopFolderUpdated
===================
*/
bool SyncProfile::isTopFolderUpdated(const SyncFolder &folder, hash64_t hash) const
{
    QByteArray path = getFilePath(hash);
    const SyncFile &file = folder.files().value(hash64(QByteArray(path).remove(path.indexOf('/'), path.size())));

    return file.updated() && file.precedence();
}

/*
===================
SyncProfile::isAnyFolderCaseSensitive
===================
*/
bool SyncProfile::isAnyFolderCaseSensitive() const
{
    for (const auto &folder : m_folders)
        if (folder.caseSensitive())
            return true;

    return false;
}

/*
===================
SyncProfile::countExistingFolders
===================
*/
int SyncProfile::countExistingFolders() const
{
    int n = 0;

    for (const auto &folder : m_folders)
        if (folder.exists())
            n++;

    return n;
}

/*
===================
SyncProfile::hasInsufficientFolders
===================
*/
bool SyncProfile::hasInsufficientFolders() const
{
    if (m_folders.size() < 2)
        return false;

    return countExistingFolders() < 2;
}

/*
===================
SyncProfile::hasMissingFolders
===================
*/
bool SyncProfile::hasMissingFolders() const
{
    for (const auto &folder : m_folders)
        if (!folder.exists())
            return true;

    return false;
}

/*
===================
SyncProfile::m_partiallySynchronized
===================
*/
bool SyncProfile::partiallySynchronized() const
{
    for (const auto &folder : m_folders)
        if (folder.partiallySynchronized())
            return true;

    return false;
}

/*
===================
SyncProfile::folderByIndex
===================
*/
SyncFolder *SyncProfile::folderByIndex(QModelIndex index)
{
    if (!index.isValid())
        return nullptr;

    for (auto &folder : m_folders)
        if (folder.path() == index.data(Qt::DisplayRole).toString().toUtf8())
            return &folder;

    return nullptr;
}

/*
===================
SyncProfile::folderByPath
===================
*/
SyncFolder *SyncProfile::folderByPath(const QString &path)
{
    for (auto &folder : m_folders)
        if (folder.path().compare(path.toUtf8(), folder.caseSensitive() ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0)
            return &folder;

    return nullptr;
}

/*
===================
SyncProfile::checkForRenamedFolders

Detects only changes in the case of folder names
===================
*/
void SyncProfile::checkForRenamedFolders()
{
    if (isAnyFolderCaseSensitive())
        return;

    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        if (!folderIt->active() || !folderIt->bidirectional())
            continue;

        for (Files::iterator renamedFolderIt = folderIt->files().begin(); renamedFolderIt != folderIt->files().end(); ++renamedFolderIt)
        {
            syncApp->throttleDown();

            // Only a newly added folder can indicate that the case of folder name was changed
            if (renamedFolderIt->file() || !renamedFolderIt->newlyAdded() || !renamedFolderIt->exists() || renamedFolderIt->corrupted())
                continue;

            // Skips if the folder is already scheduled to be moved, especially when there are three or more sync folders
            if (renamedFolderIt->locked())
                continue;

            QByteArray renamedFolderPath(getFilePath(renamedFolderIt.key()));
            bool abort = false;

            // Aborts if the folder doesn't exist in any other sync folder
            for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                if (folderIt == otherFolderIt)
                    continue;

                if (!otherFolderIt->active())
                    continue;

                QByteArray otherFolderFullPath(otherFolderIt->path());
                otherFolderFullPath.append(renamedFolderPath);

                if (!QFileInfo::exists(otherFolderFullPath))
                {
                    abort = true;
                    break;
                }
            }

            if (abort)
                continue;

            // Adds folders from other sync folders for renaming
            for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                syncApp->throttleDown();

                if (folderIt == otherFolderIt)
                    continue;

                if (!otherFolderIt->active())
                    continue;

                QByteArray otherFolderFullPath(otherFolderIt->path());
                otherFolderFullPath.append(renamedFolderPath);
                QByteArray otherCurrentFolderName;
                QByteArray otherCurrentFolderPath;

                QByteArray newFolderName(renamedFolderPath);
                newFolderName.remove(0, newFolderName.lastIndexOf("/") + 1);

                QFileInfo otherFolder = FileManager::getCurrentFileInfo(otherFolderFullPath);

                if (otherFolder.exists())
                {
                    otherCurrentFolderName = otherFolder.fileName().toUtf8();
                    otherCurrentFolderPath = otherFolder.filePath().toUtf8();
                    otherCurrentFolderPath.remove(0, otherFolderIt->path().size());
                }

                // Both folder names should differ in case
                if (otherCurrentFolderName.compare(newFolderName, Qt::CaseSensitive) == 0)
                    continue;

                hash64_t otherFolderHash = hash64(otherCurrentFolderPath);

                // Skips if the folder in another sync folder is already in the renaming list
                if (otherFolderIt->hasFolderToRename(otherFolderHash))
                    continue;

                QByteArray folderFullPath(folderIt->path());
                folderFullPath.append(renamedFolderPath);

                // Finally, adds the folder from other sync folder to the renaming list
                otherFolderIt->addFolderToRename(otherFolderHash, renamedFolderPath, otherCurrentFolderPath, FileManager::getAttributes(folderFullPath));

                // Do not reorder these, as it could lead to a crash because sometimes
                // renamedFolderIt and otherFolderHash both lead to the same sync file
                renamedFolderIt->lock();
                folderIt->files().remove(otherFolderHash);

                otherFolderIt->files()[otherFolderHash].lock();

                // Marks all subdirectories of the renamed folder in our sync folder as locked
                QDirIterator dirIterator(folderFullPath, QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);

                if (dirIterator.hasNext())
                {
                    dirIterator.next();

                    QByteArray path(dirIterator.filePath().toUtf8());
                    path.remove(0, folderIt->path().size());
                    hash64_t hash = hash64(path);

                    if (folderIt->files().contains(hash))
                        folderIt->files()[hash].lockInternally();
                }

                // Marks all subdirectories of the folder that doesn't exist anymore in our sync folder as to be removed using the path() from other sync folder
                QByteArray oldFullPath(folderIt->path());
                oldFullPath.append(otherCurrentFolderPath);
                QDirIterator oldDirIterator(oldFullPath, QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);

                if (oldDirIterator.hasNext())
                {
                    oldDirIterator.next();

                    QByteArray path(oldDirIterator.filePath().toUtf8());
                    path.remove(0, folderIt->path().size());
                    folderIt->files().remove(hash64(path));
                }

                // Marks all subdirectories of the current folder in other sync folder as to be locked
                QByteArray otherFullPathToRename(otherFolderIt->path());
                otherFullPathToRename.append(otherCurrentFolderPath);
                QDirIterator otherDirIterator(otherFullPathToRename, QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);

                if (otherDirIterator.hasNext())
                {
                    otherDirIterator.next();

                    QByteArray path(otherDirIterator.filePath().toUtf8());
                    path.remove(0, otherFolderIt->path().size());
                    hash64_t hash = hash64(path);

                    if (otherFolderIt->files().contains(hash))
                        otherFolderIt->files()[hash].lockInternally();
                }
            }
        }
    }

    DEBUG_TIMESTAMP("Checked for changed case of folders.");
}

/*
===================
SyncProfile::checkForMovedFiles

Detects moved & renamed files()
===================
*/
void SyncProfile::checkForMovedFiles()
{
    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        syncApp->throttleDown();

        if (!folderIt->active() || !folderIt->bidirectional())
            continue;

        FilePointerList missingFiles;
        FilePointerList newFiles;

        // Finds files that no longer exist in our sync folder
        for (Files::iterator missingFileIt = folderIt->files().begin(); missingFileIt != folderIt->files().end(); ++missingFileIt)
            if (missingFileIt->file() && !missingFileIt->exists() && missingFileIt->size >= movedFileMinSize())
                missingFiles.emplace(missingFileIt.key(), &missingFileIt.value());

        removeDuplicatesBySizeAndDate(missingFiles);

        if (missingFiles.isEmpty())
            continue;

        // Finds files that are new in our sync folder
        for (Files::iterator newFileIt = folderIt->files().begin(); newFileIt != folderIt->files().end(); ++newFileIt)
            if (newFileIt->file() && newFileIt->newlyAdded() && newFileIt->exists() && !newFileIt->corrupted() && newFileIt->size >= movedFileMinSize())
                newFiles.emplace(newFileIt.key(), &newFileIt.value());

        removeDuplicatesBySizeAndDate(newFiles);

        for (FilePointerList::iterator newFileIt = newFiles.begin(); newFileIt != newFiles.end(); ++newFileIt)
        {
            bool abort = false;
            const SyncFile *movedFile = nullptr;
            hash64_t movedFileHash;
            hash64_t newFileHash;
            QByteArray movedFilePath;

            // Searches for a match between a missed file and a newly added file
            for (FilePointerList::iterator missingFileIt = missingFiles.begin(); missingFileIt != missingFiles.end(); ++missingFileIt)
            {
                syncApp->throttleDown();

                if (!missingFileIt.value()->sameSizeAndDate(*newFileIt.value()))
                    continue;

                if (!checkChecksums(*folderIt, missingFileIt.key().data, *folderIt, newFileIt.key().data))
                    break;

                movedFile = &folderIt->files()[missingFileIt.key()];
                movedFileHash = missingFileIt.key().data;
                newFileHash = newFileIt.key().data;
                movedFilePath = getFilePath(movedFileHash);
                break;
            }

            if (!movedFile)
                continue;

            // Additional checks for other sync folders
            for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                if (folderIt == otherFolderIt)
                    continue;

                if (!otherFolderIt->active())
                    continue;

                if (!otherFolderIt->files().contains(movedFileHash))
                    continue;

                abort = true;
                const SyncFile &fileToMove = otherFolderIt->files().value(movedFileHash);

                // If the file that needs to move does not exist
                if (!fileToMove.exists())
                    break;

                // If the file that needs to move is corrupted
                if (fileToMove.corrupted())
                    break;

                if (fileToMove.readOnly())
                    break;

                // If a file already exists at the destination location in the database
                if (otherFolderIt->files().contains(newFileIt.key()))
                    break;

                QByteArray newFullPath(otherFolderIt->path());
                newFullPath.append(getFilePath(newFileIt.key()));

                // If a file already exists at the destination location on disk
                if (QFileInfo::exists(newFullPath))
                {
                    // Both paths should differ, as in the case of changing case of parent folder name, the file still exists in the destination path
                    if (folderIt->caseSensitive() || getFilePath(newFileIt.key()).compare(movedFilePath, Qt::CaseInsensitive) != 0)
                        break;
                }

                // If the file that needs to move and the moved file don't have the same size and modified date
                if (!fileToMove.sameSizeAndDate(*movedFile))
                    break;

                // If the file hashes differ from each other
                if (!checkChecksums(*otherFolderIt, movedFileHash, *folderIt, movedFileHash))
                    break;

                abort = false;
            }

            if (abort)
                continue;

            newFileIt.value()->lock();
            folderIt->files().remove(movedFileHash);

            QByteArray newPathToFile = getFilePath(newFileIt.key());
            QByteArray fullNewPathToFile = folderIt->path();
            fullNewPathToFile.append(newPathToFile);

            // Adds files for moving
            for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                if (folderIt == otherFolderIt)
                    continue;

                if (!otherFolderIt->active())
                    continue;

                QByteArray pathToMove(otherFolderIt->path());
                pathToMove.append(movedFilePath);

                otherFolderIt->files()[movedFileHash].lock();

                QByteArray fromPath = movedFilePath;

                // Removes the old file to move operation in cases where the file was not moved or
                // renamed in other sync folders, but was moved or renamed in the main sync folder again
                if (otherFolderIt->hasFileToMove(movedFileHash))
                {
                    fromPath = otherFolderIt->filesToMove()[movedFileHash].fromPath;
                    otherFolderIt->removeFileToMove(movedFileHash);
                }

                otherFolderIt->addFileToMove(newFileHash, newPathToFile, fromPath, FileManager::getAttributes(fullNewPathToFile));

#if !defined(Q_OS_WIN) && defined(PRESERVE_MODIFICATION_DATE_ON_LINUX)
                const SyncFile &fileToMove = otherFolderIt->files().value(movedFileHash);
                syncApp->fileManager()->setModificationDate(pathToMove, QFileInfo(fullNewPathToFile).lastModified());
#endif
            }
        }
    }

    DEBUG_TIMESTAMP("Checked for moved/renamed files.");
}

/*
===================
SyncProfile::checkForAddedFiles

Checks for added/modified files() and folders
===================
*/
void SyncProfile::checkForAddedFiles()
{
    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
        {
            if (folderIt == otherFolderIt || !otherFolderIt->exists() || !otherFolderIt->bidirectional())
                continue;

            if (!folderIt->active())
                break;

            for (Files::iterator otherFileIt = otherFolderIt->files().begin(); otherFileIt != otherFolderIt->files().end(); ++otherFileIt)
            {
                syncApp->throttleDown();

                if (!otherFolderIt->active())
                    break;

                if (!otherFileIt.value().exists())
                    continue;

                const SyncFile &file = folderIt->files().value(otherFileIt.key());
                const SyncFile &otherFile = otherFileIt.value();

                if (file.corrupted() || otherFile.corrupted())
                    continue;

                if (file.lockedFully() || otherFile.lockedFully())
                    continue;

                bool alreadyAdded = folderIt->hasFileToCopy(otherFileIt.key());
                bool hasNewer = alreadyAdded && folderIt->filesToCopyModifiedDate(otherFileIt.key()) < otherFile.modifiedDate;

                // Removes a file path from the "to remove" list if the file was updated
                if (otherFile.file())
                {
                    if (otherFile.updated())
                        otherFolderIt->removeFileToRemove(otherFileIt.key());

                    if (file.updated() || (otherFile.exists() && folderIt->hasFileToRemove(otherFileIt.key()) && !otherFolderIt->hasFileToRemove(otherFileIt.key())))
                        folderIt->removeFileToRemove(otherFileIt.key());
                }
                else if (otherFile.folder())
                {
                    if (otherFile.updated())
                        otherFolderIt->removeFolderToRemove(otherFileIt.key());

                    if (file.updated() || (otherFile.exists() && folderIt->hasFolderToRemove(otherFileIt.key()) && !otherFolderIt->hasFolderToRemove(otherFileIt.key())))
                        folderIt->removeFolderToRemove(otherFileIt.key());
                }

                // Checks for the newest version of a file in case if we have three folders or more
                if (alreadyAdded && !hasNewer)
                    continue;

                if (conflictResolution() != SyncProfile::Automatically)
                {
                    if (folderIt->files().contains(otherFileIt.key()) && file.olderThan(otherFile))
                    {
                        if (file.updated() && otherFile.updated())
                        {
                            QByteArray path(getFilePath(otherFileIt.key()));

                            if (conflictResolution() == SyncProfile::RenameBoth)
                            {
                                folderIt->addConflictedFileToRename(otherFileIt.key(), path);
                                folderIt->removeFileToRemove(otherFileIt.key());

                                otherFolderIt->addConflictedFileToRename(otherFileIt.key(), path);
                                otherFolderIt->removeFileToRemove(otherFileIt.key());
                            }
                            // A conflict has detected notification
                            else
                            {
                                QString type("profile_" + name());
                                QString title(tr("A conflict has detected in %1 profile (%2)").arg(name(), path));
                                syncApp->tray()->notifyWithCooldown(type, title, "", QSystemTrayIcon::Warning);
                            }

                            folderIt->files()[otherFileIt.key()].setConflicted(true);
                            otherFolderIt->files()[otherFileIt.key()].setConflicted(true);
                            continue;
                        }
                    }
                }

                if ((!folderIt->files().contains(otherFileIt.key()) || file.olderThan(otherFile) ||
                     // Makes mirroring properly resynchronize a file if it differs
                     (folderIt->mirroring() && !file.sameSizeAndDate(otherFile)) ||
                     // Or if other folders has a new version of a file and our file was removed
                     (!file.exists() && (otherFile.updated() || isTopFolderUpdated(*otherFolderIt, otherFileIt.key().data)))))
                {
                    QByteArray path = getFilePath(otherFileIt.key());

                    if (otherFile.file())
                    {
                        if (otherFolderIt->hasFileToRemove(otherFileIt.key()))
                            continue;

                        QByteArray to(path);
                        QByteArray from(otherFolderIt->path());
                        from.append(path);

                        folderIt->addFileToCopy(otherFileIt.key(), to, from, otherFile.modifiedDate);
                        folderIt->removeFileToRemove(otherFileIt.key());
                    }
                    else if (otherFile.folder())
                    {
                        if (otherFolderIt->hasFolderToRemove(otherFileIt.key()))
                            continue;

                        folderIt->addFolderToCreate(otherFileIt.key(), path, otherFile.attributes);
                        folderIt->removeFolderToRemove(otherFileIt.key());
                    }
                }
            }
        }
    }

    DEBUG_TIMESTAMP("Checked for added/modified files and folders.");
}

/*
===================
SyncProfile::checkForRemovedFiles
===================
*/
void SyncProfile::checkForRemovedFiles()
{
    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        if (!folderIt->bidirectional())
            continue;

        for (Files::iterator fileIt = folderIt->files().begin() ; fileIt != folderIt->files().end();)
        {
            syncApp->throttleDown();

            if (!folderIt->active())
                break;

            if (fileIt->exists() || fileIt->corrupted() || fileIt->lockedFully())
            {
                ++fileIt;
                continue;
            }

            if (fileIt->file())
            {
                if (folderIt->hasFileToMove(fileIt.key()) ||
                    folderIt->hasFileToCopy(fileIt.key()) ||
                    folderIt->hasFileToRemove(fileIt.key()))
                {
                    ++fileIt;
                    continue;
                }
            }
            else if (fileIt->folder())
            {
                if (folderIt->hasFolderToRename(fileIt.key()) ||
                    folderIt->hasFolderToCreate(fileIt.key()) ||
                    folderIt->hasFolderToRemove(fileIt.key()))
                {
                    ++fileIt;
                    continue;
                }
            }

            // Aborts if a removed file still exists, but with a different case
            if (!folderIt->caseSensitive())
            {
                if (hasFilePath(fileIt.key()))
                {
                    QString path(folderIt->path());
                    path.append(getFilePath(fileIt.key()));

                    if (QFileInfo::exists(path))
                    {
                        ++fileIt;
                        continue;
                    }
                }
            }

            // Prevents the removal of folders that do not have a file path in any sync folders().
            // This fixes the issue where, after renaming the case of a folder containing nested folders,
            // the nested folders from their previous location would incorrectly be detected as removed.
            // This was caused by the database retaining the old hashes of the renamed nested folders().
            // This could also lead to the deletion of the sync folder itself, as the profile does not have paths under these old hashes.
            if (!hasFilePath(fileIt.key()))
            {
                ++fileIt;
                continue;
            }

            // Adds files from other folders for removal
            for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                if (folderIt == otherFolderIt || !otherFolderIt->active())
                    continue;

                if (otherFolderIt->contributing())
                    continue;

                const SyncFile &fileToRemove = otherFolderIt->files().value(fileIt.key());

                if (fileToRemove.exists())
                {
                    if (fileToRemove.readOnly())
                        continue;

                    QByteArray path = getFilePath(fileIt.key());

                    if (fileIt.value().folder())
                        otherFolderIt->addFolderToRemove(fileIt.key(), path);
                    else
                        otherFolderIt->addFileToRemove(fileIt.key(), path);
                }
                else
                {
                    otherFolderIt->files().remove(fileIt.key());
                }
            }

            fileIt = folderIt->files().erase(static_cast<Files::const_iterator>(fileIt));
        }
    }

    DEBUG_TIMESTAMP("Checked for removed files.");
}

/*
===================
SyncProfile::checkChecksumDifferences
===================
*/
void SyncProfile::checkChecksumDifferences()
{
    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        if (!folderIt->exists())
            continue;

        for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
        {
            if (folderIt == otherFolderIt || !otherFolderIt->exists() || !otherFolderIt->bidirectional())
                continue;

            if (!folderIt->active())
                break;

            for (Files::iterator otherFileIt = otherFolderIt->files().begin(); otherFileIt != otherFolderIt->files().end(); ++otherFileIt)
            {
                syncApp->throttleDown();

                if (syncApp->syncManager()->quitting())
                    return;

                if (!otherFolderIt->active())
                    break;

                if (!otherFileIt.value().exists())
                    continue;

                if (otherFolderIt->hasFileToCopy(otherFileIt.key()))
                    continue;

                auto fileIt = folderIt->files().find(otherFileIt.key());

                if (fileIt == folderIt->files().end())
                    continue;

                if (fileIt->folder() || otherFileIt->folder())
                    continue;

                if (otherFileIt->conflicted())
                    continue;

                if (fileIt->corrupted() || otherFileIt->corrupted())
                    continue;

                if (fileIt->lockedFully() || otherFileIt->lockedFully())
                    continue;

                if (folderIt->hasFileToCopy(otherFileIt.key()))
                    continue;

                if (!checkChecksums(*folderIt, otherFileIt.key().data, *otherFolderIt, otherFileIt.key().data))
                {
                    QByteArray path(getFilePath(otherFileIt.key()));

                    if (conflictResolution() == SyncProfile::Automatically)
                    {
                        bool alreadyAdded = folderIt->hasFileToCopy(otherFileIt.key());
                        bool hasNewer = alreadyAdded && otherFileIt->checksumUpdated();
                        bool copy = false;

                        // Checks for the newest version of a file in case if we have three folders or more
                        if (alreadyAdded && !hasNewer)
                            continue;

                        if (folderIt->bidirectional())
                        {
                            if (fileIt->checksumUpdated() && !otherFileIt->checksumUpdated())
                                copy = true;
                        }
                        else
                        {
                            copy = true;
                            otherFolderIt->setDatabaseDirty();
                        }

                        if (copy)
                        {
                            if (otherFolderIt->hasFileToRemove(otherFileIt.key()))
                                continue;

                            QByteArray to(path);
                            QByteArray from(otherFolderIt->path());
                            from.append(path);

                            folderIt->addFileToCopy(otherFileIt.key(), to, from, otherFileIt->modifiedDate);
                            folderIt->removeFileToRemove(otherFileIt.key());
                            continue;
                        }
                    }

                    bool blockNotification = false;

                    if (conflictResolution() == SyncProfile::Automatically)
                        if (!fileIt->checksumUpdated() && otherFileIt->checksumUpdated())
                            blockNotification = true;

                    if (conflictResolution() == SyncProfile::RenameBoth)
                    {
                        folderIt->addConflictedFileToRename(otherFileIt.key(), path);
                        folderIt->removeFileToRemove(otherFileIt.key());

                        otherFolderIt->addConflictedFileToRename(otherFileIt.key(), path);
                        otherFolderIt->removeFileToRemove(otherFileIt.key());
                    }
                    // A conflict has detected notification
                    else if (!blockNotification)
                    {
                        QString type("profile_" + name());
                        QString title(tr("A conflict has detected in %1 profile (%2)").arg(name(), path));
                        syncApp->tray()->notifyWithCooldown(type, title, "", QSystemTrayIcon::Warning);
                    }

                    if (!fileIt->checksumUpdated() && !otherFileIt->checksumUpdated())
                    {
                        fileIt->setConflicted(true);
                        otherFileIt->setConflicted(true);
                    }
                    else
                    {
                        if (fileIt->checksumUpdated())
                            fileIt->setConflicted(true);

                        if (otherFileIt->checksumUpdated())
                            otherFileIt->setConflicted(true);
                    }
                }
            }
        }
    }

    DEBUG_TIMESTAMP("Checked for checksum mismatches.");
}

/*
===================
SyncProfile::checkBinaryDifferences
===================
*/
void SyncProfile::checkBinaryDifferences()
{
    DEBUG_SET_TIMER();

    if (folders().size() < 2)
        return;

    auto folderIt = folders().begin();

    while (folderIt != folders().end())
    {
        for (auto fileIt = folderIt->files().begin(); fileIt != folderIt->files().end(); ++fileIt)
        {
            syncApp->throttleDown();

            if (syncApp->syncManager()->quitting())
                return;

            if (!folderIt->active())
                break;

            if (!fileIt->file() || fileIt->newlyAdded())
                continue;

            if (fileIt->updated() || fileIt->attributesUpdated())
                continue;

            if (fileIt->conflicted() || fileIt->corrupted())
                continue;

            bool skip = false;

            for (auto otherFolderIt = std::next(folders().begin()); otherFolderIt != folders().end(); ++otherFolderIt)
            {
                const auto otherFileIt = otherFolderIt->files().constFind(fileIt.key());

                if (otherFileIt == otherFolderIt->files().cend())
                {
                    skip = true;
                    break;
                }

                if (!otherFileIt->file() || otherFileIt->newlyAdded())
                {
                    skip = true;
                    break;
                }

                if (otherFileIt->updated() || otherFileIt->attributesUpdated())
                {
                    skip = true;
                    break;
                }

                if (otherFileIt->conflicted() || otherFileIt->corrupted())
                {
                    skip = true;
                    break;
                }

            }

            if (skip)
                continue;

            QStringList paths;
            QByteArray relativePath = getFilePath(fileIt.key());

            for (auto &folder : folders())
            {
                if (!folder.active())
                    continue;

                paths.emplaceBack(folder.path());
                paths.last().append(relativePath);
            }

            if (!syncApp->fileManager()->compareBinary(paths))
            {
                for (auto &folder : folders())
                {
                    if (!folder.active())
                        continue;

                    auto otherFileIt = folder.files().find(fileIt.key().data);

                    if (otherFileIt == folder.files().end())
                        break;

                    if (conflictResolution() == RenameBoth)
                    {
                        folder.addConflictedFileToRename(otherFileIt.key(), relativePath);
                        folder.removeFileToRemove(otherFileIt.key());
                    }
                    else
                    {
                        QString type("profile_" + name());
                        QString title(tr("A conflict has detected in %1 profile (%2)").arg(name(), relativePath));
                        syncApp->tray()->notifyWithCooldown(type, title, "", QSystemTrayIcon::Warning);
                    }

                    otherFileIt->setConflicted(true);
                }
            }
        }

        if (!folderIt->active())
        {
            folderIt++;
            continue;
        }

        break;
    }

    DEBUG_TIMESTAMP("Checked for binary mismatches.");
}

/*
===================
SyncProfile::synchronizeFileAttributes
===================
*/
void SyncProfile::synchronizeFileAttributes()
{
    DEBUG_SET_TIMER();

    for (auto folderIt = folders().begin(); folderIt != folders().end(); ++folderIt)
    {
        if (!folderIt->exists())
            continue;

        for (auto otherFolderIt = folders().begin(); otherFolderIt != folders().end(); ++otherFolderIt)
        {
            if (folderIt == otherFolderIt || !otherFolderIt->exists())
                continue;

            if (!folderIt->active())
                break;

            for (Files::iterator otherFileIt = otherFolderIt->files().begin(); otherFileIt != otherFolderIt->files().end(); ++otherFileIt)
            {
                if (!otherFolderIt->active())
                    break;

                if (!otherFileIt.value().exists())
                    continue;

                if (otherFileIt.value().corrupted())
                    continue;

                syncApp->throttleDown();

                const SyncFile &file = folderIt->files().value(otherFileIt.key());
                const SyncFile &otherFile = otherFileIt.value();

                if (file.lockedFully() || otherFile.lockedFully())
                    continue;

                if (!file.exists() || !otherFile.exists())
                    continue;

                if (file.corrupted() || otherFile.corrupted())
                    continue;

                if (file.olderAttributesThan(otherFile))
                {
                    QByteArray filePath(getFilePath(otherFileIt.key()));

                    QByteArray from(otherFolderIt->path());
                    from.append(filePath);

                    QByteArray to(folderIt->path());
                    to.append(filePath);

                    attributes_t newAttributes = FileManager::getAttributes(from);

                    if (FileManager::setAttribute(to, newAttributes))
                    {
                        SyncFile &file = folderIt->files()[otherFileIt.key()];
                        file.attributes = newAttributes;
                        folderIt->setDatabaseDirty();
                    }
                }
            }
        }
    }

    DEBUG_TIMESTAMP("Synchronized file attributes.");
}
