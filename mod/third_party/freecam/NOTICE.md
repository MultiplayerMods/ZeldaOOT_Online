# Free Cam provenance

Camera behavior and the z3D ABI declarations are adapted from:
https://github.com/Roberto-Nessy/OoT3D_Standalone_Free_Cam
Commit: 47d2cf74185438ae0360ec13ab1f7c00f26388ce
Author: Roberto-Nessy. The original project's README and acknowledgements are
preserved in README-upstream.md. Its credits include gamestabled, the OoT
decompilation team, Ura Yukimitsu, Hylian Freddy and the OoT3DR team.


Adaptations: one existing OoT3D Online bootstrap, fixed private state, minimal
IRRST IPC adapter, no upstream loader/framebuffer overlay, local bridge settings,
proper L+R chord, finite math loops, null collision guards, shared hook ABI and
native-camera fallback. The input service protocol was checked against the
upstream adapter credited there to devkitPro/libctru; its implementation is not
vendored here.
