# Introduction

**SyncManager** is a lightweight synchronization manager that helps synchronize files and folders across different locations. The utility is primarily designed to run in the background in the system tray, silently launched at system startup, to automatically synchronize files at maximum speed and use as little memory as possible.

SyncManager lets you synchronize your data using three synchronization modes: manual, automatic (adaptive), or automatic (fixed). Manual syncing mode lets you decide what and when to synchronize data, while automatic (adaptive) mode synchronizes data based on its average synchronization time, and automatic (fixed) mode synchronizes data at predetermined intervals.

It also offers three distinct synchronization types: two-way, one-way, and one-way update, allowing you to synchronize data between folders in different ways. Furthermore, it has filtering and customizable versioning settings. You can also decide how to handle old versions of files and folders: move them to the trash, delete them permanently, or version them in a special folder.

<img width="49%" height="auto" alt="SyncManager" src="https://github.com/user-attachments/assets/38b46008-c0dc-4a8c-93d1-467935cf6d3c" />
<img width="49%" height="auto" alt="SyncManager_2 3" src="https://github.com/user-attachments/assets/83d4dd12-540a-4eaa-bddd-f4005a4e670c" />

# How It Works
SyncManager works by keeping track of changes to your files. It follows the following steps:
1. Loads its databases from disk to remember what your files looked like during the last synchronization.
1. Scans your specified folders for files and folders, checking for any changes in file modification dates or sizes.
1. Detects changes and the type of synchronization that should be performed between folders.
1. Based on the detected changes, synchronizes files across all folders.
1. Updates its databases on disk, saving the latest file information for the next synchronization.

### Synchronization Types
SyncManager offers three distinct synchronization types, which determine how files are synchronized between your folders.
- **Two-way** - *The default type. It keeps all files and folders identical in two-way folders. If you add, delete, or change a file in one folder, the same change will happen in the other.*
- **One-way** - *A mirror image. It copies all files and folders from two-way folders. Any files in the one-way folder that don't exist in two-way folders will be deleted.*
- **One-way update** - *This mode is for simple updates. Files are copied only once from two-way folders to the one-way update folder. Unlike the one-way type, files that are deleted from two-way folders will not be deleted from the one-way update folder. This is sometimes useful, for example, for synchronizing only new photos from a camera's SD card to a designated folder.*

### Synchronization Modes
You can control when SyncManager performs its synchronization using one of three modes:
- **Manual** - *This mode gives you complete control. SyncManager will only synchronize your files when you tell it to.*
- **Automatic (Adaptive)** - *This is a smart, automatic mode. SyncManager learns the average time it takes to synchronize your files and uses that to determine the next synchronization interval. This interval is multiplied by a user-defined frequency multiplier. The minimum interval is 1 second.*
- **Automatic (Fixed)** - *This is a simple, scheduled mode. SyncManager will synchronize your files at a specific, regular time interval that you set.*

### Detection of Case-Changed Folders
#### *(Only for case-insensitive systems)*
Since SyncManager doesn't store the original paths of files in a database, it relies on a filepath comparison-based approach between synchronization folders to detect case changes in folder names. It compares the current filename of a newly renamed folder in one location with the corresponding folder's filenames in other locations (if they exist), checking for differences in case naming. If a difference is found, SyncManager considers the case of the folder was changed and renames folders accordingly, matching the folder's filename in the source location.

### Detection of Moved and Renamed Files
SyncManager uses a clever method to determine if a file was moved or renamed. This allows SyncManager to move files directly instead of deleting and re-copying them. It looks for matches between removed and new files based on their modified date and size. If a match is found, the file is considered to be the same, and SyncManager renames or moves the corresponding files in other locations to match the new location in the source. In cases where there are multiple matches with the same modified date and size, SyncManager falls back to the standard synchronization method, copying files from one location to another.

### File Delta Copying
While standard file synchronization replaces a destination file with an entirely new copy of the source file, delta synchronization utilizes a more efficient block-level approach. It only synchronizes the specific blocks of data that were actually changed. Once the synchronization is complete, the destination file is overwritten, and older versions of that file cannot be recovered. This could be ideal for synchronizing large files, as it significantly reduces wear and tear on your storage drives.

### Comparison Modes
Sometimes file metadata is the same, but its content doesn't match due to data corruption, bit rot, or some other reasons. Content comparison helps to catch such changes using the following options:
- **Checksum Comparison** - *Calculates and compares file hashes to detect differences, and saves them to the database for future comparison.*
- **Binary Comparison** - *Reads and compares files in multi-byte chunks as fast as possible to verify exact contents.*

Additional comparison between options:
|  | Checksum Comparison | Binary Comparison | 
| --- | --- | --- |
| Performance | 20-30% Slower | Faster |
| Memory usage | Same | Uses additional memory |
| Database size | 50% Bigger | Same |
| Automatic conflict resolution | Can detect and re-copy good copies to replace files whose checksums differ | None |

### Deletion Modes
When SyncManager needs to synchronize a file from one location to another but finds an older version of the file in the destination, it must delete the existing file first. You can choose how it handles these deletions:
- **Move files to Trash** - *(The file is sent to your computer's Recycle Bin or Trash, allowing you to recover it later. Note that this doesn't immediately free up storage space)*
- **Versioning** - *(The old file is saved in a special versioning folder. This is a great way to keep a history of your files)*
- **Delete Files Permanently** - *(The file is deleted immediately and cannot be recovered. This option frees up storage space right away. However, please be aware that this could be dangerous and may lead to data loss)* 
 
### Versioning Formats and Locations
If you choose to use the versioning deletion mode, you can customize how and where your old files are stored.

#### Versioning Formats
- **File timestamp before extension** - *(A timestamp is added right before the file's extension. For example, document.txt becomes document_2025_08_08_08_15_412.txt)*
- **File timestamp after extension** - *(The timestamp is added after the file's extension. For example, document.txt becomes document.txt_2025_08_08_08_15_412.txt)*
- **Folder timestamp** - *(Old files are moved into a new folder named with a timestamp, while keeping their original filename. For example, document.txt would be moved to a folder named 2025_08_08_08_15_412/document.txt)*
- **Last version** - *(This option only keeps the most recently deleted version of a file. Any older versions are overwritten)*

#### Versioning Location
1. **Locally** - Old files are stored in a new folder, next to your synchronization folder. This new folder will have the same name as the synchronization folder, plus a special designated postfix.
2. **Custom Location** - You can specify a separate location for all your versioned files. SyncManager will then organize them into folders like [Custom location]/[Profile name].

### Filtering
You can prevent certain files from being synchronized using SyncManager's filtering options.
- **Minimum file size** - *(Set a minimum file size. Files outside this range will be ignored)*
- **Maximum file size** - *(Set a maximum file size. Files outside this range will be ignored)*
- **Minimum size for a moved file** - *(The size at which files start being detected as moved or renamed. Files lower than that size will be copied instead of being renamed or moved)*
- **Minimum size for delta copying** - *(The size at which files start being delta copied. Files lower than that size will be deleted and fully copied)*
- **Include** - *(Only files that match your criteria will be synchronized)*
- **Exclude** - *(Files that match your criteria will be ignored and not synchronized)*
- **Ignore System Files** - *(Prevents hidden OS-level files from being synchronized)*
- **Ignore Hidden Files** - *(Prevents files and folders hidden by the operating system or prefixed with a dot (on Linux) from being synchronized)*
- **Ignore Empty Folders** - *(Prevents empty folders or subfolders from being synchronized)*

### Database Location
SyncManager stores a database file to keep track of your files for future synchronizations. You can choose where this database is saved:
- **Locally** - *The database is saved on your computer in a dedicated application data folder. It keeps your synchronization data separate from your actual synchronized files.*
- **Decentralized** - *The database is stored inside each of your synchronization folders, within a special hidden folder named .SyncManager. This is useful if you need to move your entire synchronization setup to another computer, as the database files will travel with your folders.*

### Conflict Resolution
Sometimes, changes are made to the same file in two different locations before a synchronization. SyncManager has several options for what to do in that case:
- Automatic - *Automatically resolve conflicts using predetermined rules.*
- Do Nothing - *Skips synchronization for conflicting files and raise a warning so you can resolve them manually.*
- Rename Both - *Preserves both versions by appending a conflict tag to the filename (e.g., photo (Conflict 2026-08-07).jpg).*

If the automatic option is used, then SyncManager has clear rules to resolve these conflicts:
- **Latest modification date wins:** - *If a file is modified in both locations, the version with the most recent modification date will overwrite the other*
- **Modified files overcome deletion:** - *If a file is modified in one folder but deleted in the other, SyncManager will prioritize the modified file. The deletion will be ignored, and the modified file will be copied*
- **Folder content changes overcome deletion:** - *If a folder has had files added or removed in one location but was completely deleted in another, the folder with the updated content will be copied*

### Indicators
- Fully synchronized.
- Partially synchronized. Some files could not be synchronized due to various reasons, such as conflicts, being opened by another program, or insufficient disk space.
- Files are currently being synchronized.
- Synchronization is paused.
- The folder cannot be accessed or is unavailable for synchronization.

### Change Detection Order
SyncManager uses sophisticated algorithms to detect changes since the last synchronization to determine which files and folders must be synchronized in the following order:
1. **File attribute changes**
1. **Case-changed folders** - *(e.g., "MyFolder" to "myfolder"*)
1. **Moved or renamed files** - *(Including case changes (e.g., "FILE.txt" to "file.txt")*)
1. **New additions and file changes**
1. **Deleted files and folders**

### Synchronization Order
Based on the changes detected, SyncManager performs the synchronization operations in the following order:
1. **Synchronizes file attributes**
1. **Renames case-changed folders**
1. **Renames and moves files**
1. **Removes deleted folders**
1. **Removes deleted files**
1. **Creates new folders**
1. **Copies new or modified files**
