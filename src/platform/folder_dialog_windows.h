#ifndef PLATFORM_FOLDER_DIALOG_WINDOWS_H
#define PLATFORM_FOLDER_DIALOG_WINDOWS_H

/**
 * Windows: the folder dialog of the Explorer (IFileOpenDialog). Unlike the old folder tree it shows the
 * folders of cloud services such as Google Drive, follows shortcuts and lets the player paste a path.
 * @param title Title of the dialog, UTF-8
 * @param default_path Folder to start in, UTF-8, or 0
 * @param shown Set to 1 if the dialog could be shown. If it is 0, the caller falls back to another dialog.
 * @return The chosen folder, UTF-8, in a static buffer, or 0 if the player cancelled
 */
const char *platform_folder_dialog_windows(const char *title, const char *default_path, int *shown);

#endif // PLATFORM_FOLDER_DIALOG_WINDOWS_H
