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

#ifndef SYNCPROFILE_H
#define SYNCPROFILE_H

#include "SyncFolder.h"
#include <QChronoTimer>
#include <QMutex>
#include <QModelIndex>

constexpr quint64 defaultFixedInterval = 1000;
constexpr quint64 defaultMovedFilesMinSize = 0;
constexpr quint64 defaultDeltaCopyingMinSize = 1024 * 1024 * 1024;

class SyncFolder;
class UnhidableMenu;

/*
===========================================================

    SyncProfile

===========================================================
*/
class SyncProfile : public QObject
{
    Q_OBJECT

public:

    enum SyncingMode
    {
        Manual,
        AutomaticAdaptive,
        AutomaticFixed
    };

    enum DeletionMode
    {
        MoveToTrash,
        Versioning,
        DeletePermanently
    };

    enum DatabaseLocation
    {
        Locally,
        Decentralized
    };

    enum VersioningFormat
    {
        FileTimestampBefore,    // Before extension
        FileTimestampAfter,     // After extension
        FolderTimestamp,
        LastVersion
    };

    enum VersioningLocation
    {
        LocallyNextToFolder,
        CustomLocation
    };

    enum ConflictResolution
    {
        Automatically,
        DoNothing,
        RenameBoth
    };

    enum Comparison
    {
        NoComparison,
        ChecksumComparison,
        BinaryComparison
    };

    explicit SyncProfile(const QString &name, const QModelIndex &index);
    ~SyncProfile();

    inline bool operator ==(const SyncProfile &other) const { return m_name == other.m_name; }

    void loadSettings();
    void saveSettings() const;
    void removeSettings() const;

    inline void setName(const QString &name) { m_name = name; }
    inline void setSyncTime(quint64 time) { m_syncTime = time; }
    inline void setLastSyncDate(const QDateTime &dateTime) { m_lastSyncDate = dateTime; }

    void setSyncHidden(bool hidden) { m_syncHidden = hidden; }
    void setSyncingMode(SyncingMode mode);
    void setSyncTimeMultiplier(quint32 multiplier);
    void setSyncIntervalFixed(quint64 interval);
    void setDetectMovedFiles(bool enable);
    void setDeltaCopying(bool enable);
    void setComparison(Comparison comparison) { m_comparison = comparison; }
    void setDeletionMode(DeletionMode mode);
    void setDatabaseLocation(DatabaseLocation location);
    void setVersioningFormat(VersioningFormat format);
    void setVersioningLocation(VersioningLocation location);
    void setConflictResolution(ConflictResolution mode);
    void setVersioningPath(const QString &path);
    void setVersioningFolder(const QString &name);
    void setVersioningPattern(const QString &pattern);
    void setFileMinSize(quint64 size);
    void setFileMaxSize(quint64 size);
    void setMovedFileMinSize(quint64 size);
    void setDeltaCopyingMinSize(quint64 size);
    void setIncludeList(const QStringList &list);
    void setExcludeList(const QStringList &list);
    inline void setSyncing(bool syncing) { m_syncing = syncing; }
    void setPaused(bool paused);
    void setIgnoreSystemFiles(bool enable);
    void setIgnoreHiddenFiles(bool enable);
    void setIgnoreEmptyFolders(bool enable);
    inline void setIndex(const QModelIndex &index) { m_index = index; }

    inline std::list<SyncFolder> &folders() { return m_folders; }
    inline const std::list<SyncFolder> &folders() const { return m_folders; }
    inline const QString &name() const { return m_name; }
    inline quint64 syncEvery() const { return m_syncEvery; }
    inline quint64 syncTime() const { return m_syncTime; }
    inline const QChronoTimer &syncTimer() const { return m_syncTimer; }
    inline const QDateTime &lastSyncDate() const { return m_lastSyncDate; }

    inline bool syncHidden() const { return m_syncHidden; }
    inline SyncingMode syncingMode() const { return m_syncingMode; }
    inline quint32 syncTimeMultiplier() const { return m_syncTimeMultiplier; }
    inline quint64 syncIntervalFixed() const { return m_syncIntervalFixed; }
    inline bool detectMovedFiles() const { return m_detectMovedFiles; }
    inline bool deltaCopying() const { return m_deltaCopying; }
    inline Comparison comparison() const { return m_comparison; }
    inline DeletionMode deletionMode() const { return m_deletionMode; }
    inline DatabaseLocation databaseLocation() const { return m_databaseLocation; }
    inline VersioningFormat versioningFormat() const { return m_versioningFormat; }
    inline VersioningLocation versioningLocation() const { return m_versioningLocation; }
    inline ConflictResolution conflictResolution() const { return m_conflictResolution; }
    inline const QString &versioningPath() const { return m_versioningPath; }
    inline const QString &versioningFolder() const { return m_versioningFolder; }
    inline const QString &versioningPattern() const { return m_versioningPattern; }
    inline quint64 fileMinSize() const { return m_fileMinSize; }
    inline quint64 fileMaxSize() const { return m_fileMaxSize; }
    inline quint64 movedFileMinSize() const { return m_movedFileMinSize; }
    inline quint64 deltaCopyingMinSize() const { return m_deltaCopyingMinSize; }
    inline const QStringList &includeList() const { return m_includeList; }
    inline const QStringList &excludeList() const { return m_excludeList; }
    inline bool syncing() const { return m_syncing; }
    inline bool paused() const { return m_paused; }
    void remove();
    inline bool toBeRemoved() const { return m_toBeRemoved; }
    inline bool ignoreSystemFiles() const { return m_ignoreSystemFiles; }
    inline bool ignoreHiddenFiles() const { return m_ignoreHiddenFiles; }
    inline bool ignoreEmptyFolders() const { return m_ignoreEmptyFolders; }
    inline QModelIndex index() const { return m_index; }

    void updateTimer();
    void updateNextSyncingTime();
    void updatePausedState();
    void resetLocks();
    void resetChecksumFlags();

    void checkForChanges();
    void syncChanges();
    bool copyFile(const QString &fileName, const QString &newName);

    void addFilePath(hash64_t hash, const QByteArray &path);
    QByteArray getFilePath(SyncHash hash) const;
    bool hasFilePath(SyncHash hash) const;
    void clearFilePaths();
    void removeUnneededFilePath(hash64_t hash);

    bool checkChecksums(const SyncFolder &first, hash64_t firstHash, const SyncFolder &second, hash64_t secondHash) const;

    bool isActive() const;
    bool isAutomatic() const;
    bool isTopFolderUpdated(const SyncFolder &folder, hash64_t hash) const;
    bool isAnyFolderCaseSensitive() const;
    int countExistingFolders() const;
    bool hasInsufficientFolders() const;
    bool hasMissingFolders() const;
    bool partiallySynchronized() const;
    SyncFolder *folderByIndex(QModelIndex index);
    SyncFolder *folderByPath(const QString &path);

Q_SIGNALS:

    void syncingModeChanged();
    void syncingTimeChanged();

private:

    void checkForRenamedFolders();
    void checkForMovedFiles();
    void checkForAddedFiles();
    void checkForRemovedFiles();
    void checkChecksumDifferences();
    void checkBinaryDifferences();
    void synchronizeFileAttributes();

    std::list<SyncFolder> m_folders;

    QString m_name;
    quint64 m_syncEvery = 0;
    quint64 m_syncTime = 0;
    QChronoTimer m_syncTimer;
    QDateTime m_lastSyncDate;

    SyncingMode m_syncingMode = Manual;
    quint64 m_syncIntervalFixed = defaultFixedInterval;
    DeletionMode m_deletionMode = MoveToTrash;
    VersioningLocation m_versioningLocation = LocallyNextToFolder;
    VersioningFormat m_versioningFormat = FileTimestampAfter;
    ConflictResolution m_conflictResolution = Automatically;
    Comparison m_comparison = NoComparison;
    QString m_versioningFolder;
    QString m_versioningPattern;
    QString m_versioningPath;
    DatabaseLocation m_databaseLocation = Decentralized;
    quint64 m_fileMinSize = 0;
    quint64 m_fileMaxSize = 0;
    quint64 m_movedFileMinSize = defaultMovedFilesMinSize;
    quint64 m_deltaCopyingMinSize = defaultDeltaCopyingMinSize;
    QStringList m_includeList;
    QStringList m_excludeList;
    quint32 m_syncTimeMultiplier = 1;
    bool m_syncHidden = false;
    bool m_syncing = false;
    bool m_paused = false;
    bool m_toBeRemoved = false;
    bool m_detectMovedFiles = true;
    bool m_deltaCopying = false;
    bool m_ignoreSystemFiles = false;
    bool m_ignoreHiddenFiles = false;
    bool m_ignoreEmptyFolders = false;

    QHash<SyncHash, QByteArray> m_filePaths;
    mutable QMutex m_filePathsMutex;
    QModelIndex m_index;
    bool m_autosave = true;
};

#endif // SYNCPROFILE_H
