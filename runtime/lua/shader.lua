---@meta

--- @brief Editor declarations for the native fyuu.shader resource tool.
--- @note This file is not a runtime module and must not enter package.path.
error("fyuu.shader: editor declarations loaded; register the native module instead")

--- @brief Supported entry stages; task denotes Slang amplification.
---@alias FyuuShaderStage "vertex"|"fragment"|"compute"|"task"|"mesh"

--- @brief Declared matrix storage direction for the resource definition.
---@alias FyuuShaderMatrixLayout "row_major"|"column_major"

--- @brief One Slang module owned by the shader resource.
---@class FyuuShaderSource
---@field name string Unique ASCII identifier used for imports and entry lookup.
---@field path string Unique virtual relative file path using forward slashes.
---@field source string Nonempty Slang source text, not bytecode or a file path.

--- @brief Selects a stage-marked, unambiguous entry in a supplied module.
---@class FyuuShaderEntryPoint
---@field module string Name of a supplied module.
---@field name string Entry function identifier.
---@field stage FyuuShaderStage Declared stage of the entry.

--- @brief Preprocessing and layout options retained with the resource.
---@class FyuuShaderOptions
---@field macros table<string, string> Object-like macros; replacement text is single-line.
---@field includes table<string, string> Virtual file paths to UTF-8 include contents.
---@field include_paths string[] Ordered virtual directories; empty string denotes root.
---@field matrix_layout FyuuShaderMatrixLayout Declared matrix storage direction.

--- @brief Complete shader resource definition; compilation and reflection belong to RHI.
---@class FyuuShaderResource
---@field modules FyuuShaderSource[] Module order preserved.
---@field entry_points FyuuShaderEntryPoint[] Entry order preserved.
---@field options FyuuShaderOptions Normalized options with documented defaults.

local shader = {}

--- @brief Validates and normalizes a shader resource definition without compiling it.
---@param sources FyuuShaderSource[] Nonempty dense array of uniquely named and pathed modules.
---@param entry_points FyuuShaderEntryPoint[] Nonempty supported stage selection, with at most one entry per stage.
---@param options? table Optional macros, virtual include files/search directories and matrix layout.
---@return FyuuShaderResource resource Owned resource definition data.
--- @throws Lua error for invalid arguments or unsupported stage combinations.
--- @note Slang compilation, linking, reflection and pipeline ABI checks remain RHI responsibilities.
function shader.Prepare(sources, entry_points, options) end

return shader
