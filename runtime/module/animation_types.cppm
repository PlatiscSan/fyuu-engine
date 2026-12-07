export module fyuu_engine:animation_types;
export namespace fyuu_engine {
	struct AnimationPlaybackOptions {
		float speed = 1; ///< Finite signed playback speed; zero holds the current pose.
		bool loop = true;
		bool playing = true;
		bool physics = true; ///< Rig simulation requires the optional Physics subsystem as well.
	};
} // namespace fyuu_engine
