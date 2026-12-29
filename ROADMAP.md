# Vaelith roadmap

See [recovery](RECOVERY.md) for the current editor and C++ work. Longer-term goals include Windows and Vulkan backends, broader graphics regression coverage, dedicated server packaging and client prediction. Connected clients currently render replicated state. Terrain collision tiles stream near active cameras and bodies. Fast objects can tunnel through thin colliders.

## Next improvements

- Isolate native execution from the editor to handle process crashes and stalled callbacks.
- Expand semantic navigation beyond the project and public header. Add snippet support and improve indexing feedback.
- Track precise per-source header dependencies and handle external edits during a build.
- Expand interactive regression coverage for docking, script attachments, completion and diagnostic navigation.
- Review collision precision, terrain streaming and performance across GPUs.
