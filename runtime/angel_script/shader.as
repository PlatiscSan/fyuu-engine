/** @brief Native signature reference for shader resource definitions. */
namespace fyuu
{
namespace shader
{
    /** @brief Validates a shader resource definition using default options. */
    dictionary@ Prepare(const array<any> &in sources, const array<any> &in entry_points);
    /** @brief Validates a shader resource definition with explicit preprocessing and layout options. */
    dictionary@ Prepare(const array<any> &in sources, const array<any> &in entry_points,
                        const dictionary &in options);
}
}
