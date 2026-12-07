/** @brief Native signature reference for binary image processing. */
namespace fyuu
{
namespace image
{
    /** @brief Decodes supported PNG/JPEG bytes into straight-alpha RGBA8.
     * @return A dictionary with pixels:string, width:int64 and height:int64.
     */
    dictionary@ Decode(const string &in encoded_image_bytes);

    /** @brief Resizes packed RGBA8 using explicit srgb or linear RGB filtering.
     * @return Complete resized pixel bytes; dimensions are the requested target dimensions.
     */
    string Resize(const string &in rgba8_pixels,
                  int64 source_width, int64 source_height,
                  int64 target_width, int64 target_height,
                  const string &in color_space);
}
}
