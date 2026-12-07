export module fyuu_engine:animation_types;
export namespace fyuu_engine {
	struct AnimationPlaybackOptions {
		float speed = 1; /**<
		 * \~english
		 * Finite signed playback speed; zero holds the current pose.
		 * \~chinese
		 * 有符号的有限播放速度。为零时保持当前姿势。
		 * \~
		 */
		bool loop = true;
		bool playing = true;
		bool physics = true; /**<
		 * \~english
		 * Rig simulation requires the optional Physics subsystem as well.
		 * \~chinese
		 * 骨架仿真还需要可选的 Physics 子系统。
		 * \~
		 */
	};
} // namespace fyuu_engine
