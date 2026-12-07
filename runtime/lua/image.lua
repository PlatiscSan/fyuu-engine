---@meta

--- @brief Editor declarations for the native fyuu.image module.
--- @note This file is not a runtime module and must not enter package.path.
error("fyuu.image: editor declarations loaded; register the native module instead")

local image = {}

--- @brief Decodes a supported PNG or JPEG byte string into packed straight-alpha RGBA8.
--- @throws Lua error for unsupported or invalid input, dimensions or allocation failure.
---@param encoded_image_bytes string Complete encoded image bytes, not a file path.
---@return string rgba8_pixels Packed RGBA bytes in rows from top to bottom.
---@return integer width Positive pixel width.
---@return integer height Positive pixel height.
function image.Decode(encoded_image_bytes) end

--- @brief Resizes packed RGBA8 pixels using the explicit RGB color space.
--- @throws Lua error for invalid dimensions, byte length, color space or allocation failure.
---@param rgba8_pixels string Exactly source_width * source_height * 4 bytes.
---@param source_width integer Positive input width.
---@param source_height integer Positive input height.
---@param target_width integer Positive output width.
---@param target_height integer Positive output height.
---@param color_space "srgb"|"linear" RGB encoding; alpha is always linear.
---@return string resized_rgba8_pixels Exactly target_width * target_height * 4 bytes.
function image.Resize(rgba8_pixels, source_width, source_height, target_width, target_height, color_space) end

return image
