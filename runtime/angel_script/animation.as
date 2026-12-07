/** @brief Native signature reference for plain skeleton, clip and skinning data preparation. */
namespace fyuu
{
namespace animation
{
    /** @brief Packs ordered joint dictionaries with parent, rest_pose and inverse_bind_matrix fields.
     * @return joint_count, names, parents, rest_pose and inverse_bind_matrices in one dictionary.
     */
    dictionary@ PrepareSkeleton(const array<any> &in joints);

    /** @brief Packs one complete local-TRS key array per joint, without sorting or resampling.
     * @return joint_count, duration, key_offsets and keys in one dictionary.
     */
    dictionary@ PrepareClip(double duration, const array<any> &in tracks);

    /** @brief Packs exactly four influences per vertex, preserving zero-based joint IDs.
     * @return joint_indices:string and joint_weights:string, sixteen bytes per vertex in each stream.
     */
    dictionary@ PrepareSkinning(int64 joint_count, const array<any> &in influences);
}
}
