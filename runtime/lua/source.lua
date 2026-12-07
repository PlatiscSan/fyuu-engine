---@meta

--- @brief Editor declarations for the native fyuu.source module.
--- @note This file is not a runtime module and must not enter package.path.
error("fyuu.source: editor declarations loaded; register the native module instead")

local source = {}

--- @brief Reads all raw bytes from a relative file in the active asset package.
--- @throws Lua error for invalid arguments, missing files or read failures.
---@param relative_file_path string Nonempty UTF-8 relative file path without parent traversal.
---@return string file_bytes Complete binary file contents, including zero bytes.
function source.Read(relative_file_path) end

return source
