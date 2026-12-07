/** @brief Native signature reference for asset-package file reading. */
namespace fyuu
{
namespace source
{
    /** @brief Reads complete binary bytes from the current asset package.
     * @param relative_file_path Package-relative UTF-8 path without roots, NUL or parent components.
     * @return All file bytes, including embedded zero bytes; an empty file returns an empty string.
     */
    string Read(const string &in relative_file_path);
}
}
