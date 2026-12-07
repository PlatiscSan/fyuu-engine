/** @brief Native signature reference for model dictionaries and encoded byte strings. */
namespace fyuu
{
namespace model
{
    /** @brief Synchronously obtains bytes for one once-URI-decoded relative file reference.
     * @note May receive parent components; the script resolves them against the main model directory.
     */
    funcdef string ExternalFileReader(const string &in file_reference);

    /** @brief Decodes the supported static gltf2/glb2 subset into a complete model dictionary.
     * @param ReadExternalFile Non-null callback, called only during Decode and never retained.
     * @return Model dictionaries with zero-based object references; packed indices remain uint32 zero-based.
     */
    dictionary@ Decode(const string &in encoded_model_bytes, const string &in format,
                       ExternalFileReader@ ReadExternalFile);
}
}
