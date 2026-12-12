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

#ifndef SYNCFILE_H
#define SYNCFILE_H

#include "Common.h"
#include <QByteArray>
#include <QDateTime>

class SyncFolder;

/*
===========================================================

    SyncFile

===========================================================
*/
class SyncFile
{
public:

    enum Flags : quint16
    {
        // The file is actually a folder
        FolderType = 0x1,
        // Exists on the disk
        Exists = 0x2,
        // Modified date or file size were changed
        Updated = 0x4,
        // Attributes were changed
        AttributesUpdated = 0x8,
        // File hash was changed
        ChecksumUpdated = 0x10,
        // A new file that never existed before
        NewlyAdded = 0x20,
        // Conflict with files in other folders because the files are different
        Conflicted = 0x40,
        // Cannot be deleted due to the read-only attribute
        ReadOnly = 0x80,
        // Scanned during synchronization to help detect hash collisions between files and to optimize memory usage
        Scanned = 0x100,
        // Not accessible or cannot be found on the disk due to corruption
        Corrupted = 0x200,
        // The folder content was changed, which prevents this folder from being deleted
        Precedence = 0x400,
        // Scheduled for renaming or moving, and must not be copied or deleted
        Locked = 0x800,
        // The same as Locked, but for internal subfolders in a case-insensitive renamed folder
        LockedInternally = 0x1000
    };

    SyncFile(){}
    SyncFile(bool folderType, QDateTime modifiedDate) : modifiedDate(modifiedDate), flags(Exists){ setFolderType(folderType); }

    bool olderThan(const SyncFile &other) const;
    bool olderAttributesThan(const SyncFile &other) const;
    bool sameSizeAndDate(const SyncFile &other) const;

    inline void setFolderType(bool value) { setFlags(FolderType, value); }
    inline void setExists(bool value) { setFlags(Exists, value); }
    inline void setUpdated(bool value) { setFlags(Updated, value); }
    inline void setAttributesUpdated(bool value) { setFlags(AttributesUpdated, value); }
    inline void setChecksumUpdated(bool value) { setFlags(ChecksumUpdated, value); }
    inline void setNewlyAdded(bool value) { setFlags(NewlyAdded, value); }
    inline void setConflicted(bool value) { setFlags(Conflicted, value); }
    inline void setReadOnly(bool value) { setFlags(ReadOnly, value); }
    inline void setScanned(bool value) { setFlags(Scanned, value); }
    inline void setCorrupted(bool value) { setFlags(Corrupted, value); }
    inline void setPrecedence(bool value) { setFlags(Precedence, value); }
    void setFlags(Flags flag, bool value) { flags = value ? (flags | flag) : (flags & ~flag); }

    inline void lock() { unlock(); flags |= Locked; }
    inline void lockInternally() { unlock(); flags |= LockedInternally; }
    inline void unlock() { flags &= ~(Locked | LockedInternally); }

    inline bool file() const { return !flag(FolderType); }
    inline bool folder() const { return flag(FolderType); }
    inline bool exists() const { return flag(Exists); }
    inline bool updated() const { return flag(Updated); }
    inline bool attributesUpdated() const { return flag(AttributesUpdated); }
    inline bool checksumUpdated() const { return flag(ChecksumUpdated); }
    inline bool newlyAdded() const { return flag(NewlyAdded); }
    inline bool conflicted() const { return flag(Conflicted); }
    inline bool readOnly() const { return flag(ReadOnly); }
    inline bool scanned() const { return flag(Scanned); }
    inline bool corrupted() const { return flag(Corrupted); }
    inline bool precedence() const { return flag(Precedence); }
    inline bool locked() const { return flag(Locked); }
    inline bool lockedInternally() const { return flag(LockedInternally); }
    inline bool lockedFully() const { return locked() || lockedInternally(); }
    inline bool flag(Flags flag) const { return flags & flag; }

    QDateTime modifiedDate;
    quint64 size = 0;
    quint16 flags = 0;
    attributes_t attributes = 0;
};

#endif // SYNCFILE_H
