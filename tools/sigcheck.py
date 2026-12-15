"""Wo Long VR: signature check for HOOK_MAP.md.

Usage:  py -3.12 sigcheck.py [path to the DECRYPTED analysis copy of WoLong.exe]
Default path: ..\\re\\WoLong_1.0.26.0_decrypted.analysis.bin (next to this repo's tools folder).

WoLong.exe is SteamStub wrapped: its .text is encrypted on disk, so the exe in the Steam
folder can not be scanned. Scan the analysis-only copy made with Steamless (never run it,
never ship it), or in the mod scan process memory after the stub has decrypted .text.

Every executable section is scanned (by section flags, not by name). Each row prints the
match count. A pass is exactly 1 match for every row, and every resolved call target,
function start and global agreeing with the address the map was written against.
Needs: pip install pefile
"""
import sys, os, re, hashlib, math, collections, struct
import pefile

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT = os.path.join(HERE, "..", "re", "WoLong_1.0.26.0_decrypted.analysis.bin")
MAP_VERSION = "1.0.26.0"
MAP_SHA256_ORIGINAL = "43600c45ced5ca7e26f717a16dc2643105bb4132d89be2d20eb1205359e16fbb"
MAP_SHA256_ANALYSIS = "0cf28212c2fbd8fbf645eec3cb6162cd3684bb15c9d065c84ce58423a62981a2"

# name, pattern, expected match rva, check
#   ("call", offset of the E8 in the match, expected callee rva)
#   ("func", match - function start, expected function start rva)
#   ("glob", offset of the disp32, offset of the instruction end, expected global rva)
SIGS = [
    ('CAM_UPDATE.call', '41 B0 01 33 D2 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? F3 0F 10 85', 27236424, ('call', 12, 23704880)),
    ('CAM_UPDATE.body', '0F 10 41 10 0F 10 51 30 0F 28 C8 0F 5C 49 20', 23704930, ('func', 50, 23704880)),
    ('PROJ_UPDATE.call', '48 8B CF C6 87 ?? ?? ?? ?? 00 E8 ?? ?? ?? ?? 48 8B DE 0F 10 03', 23705064, ('call', 10, 23705216)),
    ('PROJ_UPDATE.body', '8B 83 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? F3 0F 10 05 ?? ?? ?? ?? F3 0F 10 93', 23705572, ('func', 356, 23705216)),
    ('PROJ_PERSP.call', 'F3 0F 10 83 ?? ?? ?? ?? F3 0F 10 9B ?? ?? ?? ?? F3 0F 11 44 24 20 E8 ?? ?? ?? ?? 48 83 C4 50 5B C3 F3 0F 10 83', 23705629, ('call', 22, 23706112)),
    ('VIEW_LOOKAT.call', '0F 10 41 10 0F 10 51 30 0F 28 C8 0F 5C 49 20 C6 81 ?? ?? ?? ?? 00 E8', 23704930, ('call', 22, 23706960)),
    ('FRAMECAM_CTOR.call', '4C 8D 85 ?? ?? ?? ?? 48 8D 57 18 48 8B C8 E8 ?? ?? ?? ?? 4C 8B E0', 27244764, ('call', 14, 29113504)),
    ('FRAMECAM_CTOR.body', '0F 28 44 24 20 4C 8D B3 ?? ?? ?? ?? 0F 28 4C 24 30', 29113558, ('func', 54, 29113504)),
    ('FRAMECAM_SLOT_STORE', '09 5D A0 8B 45 80 8B D0 4C 89 A4 C7', 27244927, None),
    ('FRUSTUM_BUILD.call', '44 8B 82 ?? ?? ?? ?? 48 81 C2 ?? ?? ?? ?? 41 D1 E8 41 80 E0 01 E8 ?? ?? ?? ?? 44 8B 9C 24', 29114776, ('call', 21, 23422832)),
    ('FRUSTUM_BUILD.body', '0F 57 C0 0F 2F 03 0F 97 C0 88 43 60 0F 2F 43 04', 23422846, ('func', 14, 23422832)),
    ('VIEW_BEGIN.call', '48 8D 44 24 40 48 89 44 24 28 8B 87 ?? ?? ?? ?? 89 44 24 20 E8', 26375126, ('call', 20, 27234144)),
    ('CAMOBJ_FILL.site', '4D 8B 60 20 4C 89 65 C0 49 8B 04 24 48 8D 95', 27234743, None),
    ('CAM_COPY.call', '48 8B D3 48 8D 4C 24 30 E8 ?? ?? ?? ?? F3 0F 10 1D', 739828, ('call', 8, 864560)),
    ('VIEWSETTING_RN.body', '48 8B 82 ?? ?? ?? ?? 33 DB 48 85 C0 74 0C 8B 80', 739636, ('func', 84, 739552)),
    ('CULL_VIEWTASK.read', '0F 28 80 ?? ?? ?? ?? 0F 29 45 D0 0F 28 88 ?? ?? ?? ?? 0F 29 4D E0', 26376534, ('func', 230, 26376304)),
    ('CULL_LIGHT.read', '48 8D 97 ?? ?? ?? ?? 8B 45 90 85 C0 74 05 83 F8 03', 27264899, ('func', 1075, 27263824)),
    ('CAMDATA_MGR.site', '48 8B 05 ?? ?? ?? ?? 48 8B 48 20 48 8B 40 18 48 3B C1 74 16 0F 1F 40 00 48 8B 10 80 7A 2C 00 74 71', 996088, ('glob', 3, 7, 51471848)),
    ('PRESENT.call', '48 8B 5E 18 48 8D 8E ?? ?? ?? ?? 4C 8B C6 E8 ?? ?? ?? ?? 48 8B CB E8', 27187507, ('call', 22, 23234496)),
    ('PRESENT.body', '8B 97 ?? ?? ?? ?? 48 85 ED 0F B6 C3 8B CE 0F 45 C8', 23235166, ('func', 670, 23234496)),
    ('SWAPCHAIN_CREATE.call', '4C 8D 45 90 49 8B CF 48 8D 54 24 60 E8', 23189905, ('call', 12, 23194912)),
    ('SWAPCHAIN_CREATE.body', '8B 47 3C 89 44 24 70 48 8B 01 FF 50 50 85 C0', 23195266, ('func', 354, 23194912)),
    ('FRAME_KICK.body', '49 8B 46 08 33 D2 48 8B 58 10 49 8B 47 18', 737632, ('func', 288, 737344)),
    ('FRAME_SYNC.call', '48 8B 8D ?? ?? ?? ?? 4C 8B 70 20 4D 8B CE 48 8B 89 ?? ?? ?? ?? E8', 738523, ('call', 21, 942448)),
    ('RENDER_END.body', 'FF 15 ?? ?? ?? ?? 85 C0 75 BB 48 8B CF E8 ?? ?? ?? ?? 80 BB ?? ?? ?? ?? 00', 900651, ('func', 155, 900496)),
    ('SL_LOAD', '48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84', 21041068, ('glob', 3, 7, 42965416)),
    ('SL_SET_CONSTANTS.site', '48 8B 86 ?? ?? ?? ?? 4C 8D 86 ?? ?? ?? ?? 48 8B 96 ?? ?? ?? ?? 48 8B CB', 21042995, ('func', 179, 21042816)),
    ('SL_EVALUATE_DLSS.site', '0F 10 80 ?? ?? ?? ?? 4C 8B 90 ?? ?? ?? ?? 48 8D 54 24 30 0F 10 88', 21032779, ('func', 491, 21032288)),
    ('SL_SET_TAG.site', '0F 28 45 D0 48 8D 8A ?? ?? ?? ?? 48 8B 82 ?? ?? ?? ?? 45 8D 42 02', 21032060, ('func', 700, 21031360)),
    ('SL_SET_D3D_DEVICE.site', '80 78 01 01 75 1A 48 8B 80 ?? ?? ?? ?? 48 8B CF', 21025119, None),
    ('TICK_FIXED_DT.body', '8B 86 ?? ?? ?? ?? 0F 57 C0 8B 8E ?? ?? ?? ?? F3 0F 10 0D ?? ?? ?? ?? 48 8B 7C 24 78', 954679, ('func', 247, 954432)),
    ('TICK_FPS_APPLY.call', '48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 49 8B 55 00 0F 10 4A 40', 948613, ('call', 7, 8275392)),
    ('TICK_FPS_APPLY.glob', '0F B6 05 ?? ?? ?? ?? 3A 05 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 0F B6 C8 84 C0', 8275958, ('glob', 3, 7, 68427480)),
    ('G_APP.glob', '48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? EB 46', 8275994, ('glob', 3, 7, 68395648)),
    ('FRAME_LIMITER.loop', '48 8B C3 48 2B C7 49 3B C7 0F 83 ?? ?? ?? ?? 49 8B 7E 08', 26570256, None),
    ('FRAME_LIMITER.dtmode', 'F6 84 24 ?? ?? ?? ?? 01 0F 57 C0 74 1C 8B 9C 24', 26570656, None),
    ('FRAME_SETUP.body', 'F3 41 0F 10 84 24 ?? ?? ?? ?? F3 0F 11 45 E3 41 8B 84 24', 942679, ('func', 231, 942448)),
    ('OPT_VSYNC.load', '4C 8D 05 ?? ?? ?? ?? 48 8B CD 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 48 8D 15', 8281463, ('glob', 13, 17, 68427600)),
    ('OPT_VSYNC.present', '40 38 BE ?? ?? ?? ?? 75 45 39 3D ?? ?? ?? ?? 40 0F 94 C7 39 3D', 20983102, ('glob', 11, 15, 68427600)),
    ('OPT_DISPLAY_MODE.glob', '83 3D ?? ?? ?? ?? 01 0F B6 87 ?? ?? ?? ?? 75 0D 84 C0 74 14', 20991904, ('glob', 2, 7, 68427472)),
    ('OPT_SCALING.glob', '8B 15 ?? ?? ?? ?? 48 8D 4D 28 E8 ?? ?? ?? ?? 90 48 8B 55 28', 996329, ('glob', 2, 6, 68427664)),
    ('OPT_EFFECTS.frame', '83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06 89 BB ?? ?? ?? ?? 83 3D ?? ?? ?? ?? 01 75 06', 8278485, ('glob', 2, 7, 68427624)),
    ('OPT_EFFECTS.call', '33 D2 48 8B CB E8 ?? ?? ?? ?? 48 8D 7D D8 49 8B F6', 949072, ('call', 5, 8277728)),
    ('OPT_APPLY.call', '33 FF 48 8B 98 ?? ?? ?? ?? 48 85 DB 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? 39 BB', 8108643, ('call', 18, 8288784)),
    ('WNDPROC.activateapp', '80 B8 ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? 80 B8 ?? ?? ?? ?? 00 74 41 85 ED', 20978433, ('func', 113, 20978320)),
    ('WNDPROC.size', '83 3D ?? ?? ?? ?? 00 75 A8 E8 ?? ?? ?? ?? 48 8D 4C 24 68 E8', 20978820, ('func', 500, 20978320)),
    ('INPUT_FOCUS.site', 'FF 15 ?? ?? ?? ?? 48 39 43 48 0F 94 C0 88 83 ?? ?? ?? ?? 48 8B 7B 18', 21094128, ('func', 128, 21094000)),
    ('DISPLAY_APPLY.call', '48 8B CE E8 ?? ?? ?? ?? 40 38 BE ?? ?? ?? ?? 75 45 39 3D ?? ?? ?? ?? 40 0F 94 C7', 20983094, ('call', 3, 20991728)),
    ('RENDER_EXEC.call', '45 8B CD 4C 89 7C 24 20 4D 8B C4 48 8B D3 48 8B CF E8', 25946419, ('call', 17, 26039728)),
    ('RENDER_EXEC.body', '41 0F B7 86 ?? ?? ?? ?? 48 89 AC 24 ?? ?? ?? ?? 4C 89 BC 24', 26039911, ('func', 183, 26039728)),
    ('ENGINE_RENDER.call', '49 8B CE E8 ?? ?? ?? ?? 84 C0 49 8B CF 49 8B 07', 25948205, ('call', 3, 25946032)),
    ('RENDER_SKIP.site', '48 8B 17 48 8B CF FF 52 18 84 C0 74 1D 32 C0', 25946318, None),
    ('RENDER_NODE_RUN.call', '4D 8B CD 45 8B C4 49 8B D6 48 8B CB E8', 26040240, ('call', 12, 26041056)),
    ('VIEW_DETACH.body', '45 88 8E ?? ?? ?? ?? 48 8B A9 ?? ?? ?? ?? 48 85 ED 0F 84 ?? ?? ?? ?? 48 8B 6D 20', 27260087, ('func', 39, 27260048)),
    ('COMMIT_NEXT.body', '48 8D 9F ?? ?? ?? ?? BA ?? ?? ?? ?? 48 8B CB 4D 8B E6 E8 ?? ?? ?? ?? 44 0F B6 97', 25954561, ('func', 401, 25954160)),
    ('PREUPDATE_KICK.call', '33 C0 49 8B D6 86 85 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? 49 8B 46 08', 737613, ('call', 14, 953568)),
    ('ENGINE_DT.params', 'F3 0F 10 48 3C 8B 9C 24 ?? ?? ?? ?? F3 41 0F 11 4C 24 18', 26570721, None),
    ('VIEW_CLOCK.store', '8B 81 ?? ?? ?? ?? 4C 8B C5 89 81 ?? ?? ?? ?? 33 D2 F3 0F 11 81', 26570857, None),
    ('VIEWDATA_CLOCK.body', 'F3 0F 10 84 24 ?? ?? ?? ?? 33 C0 F3 0F 10 8C 24', 27233402, ('func', 474, 27232928)),
    ('SL_CAMERA.slot', '8B 05 ?? ?? ?? ?? 83 F8 20 73 16 49 8B 94 C0 ?? ?? ?? ?? 48 85 D2', 21025941, ('glob', 2, 6, 68444976)),
    ('SL_CAMERA.view', '0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 85', 21025974, ('glob', 3, 7, 68392112)),
    ('SL_CAMERA.proj', '0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? 0F 29 05 ?? ?? ?? ?? 0F 28 0D ?? ?? ?? ?? 0F 29 0D ?? ?? ?? ?? F3 0F 10 85', 21026110, ('glob', 3, 7, 68392240)),
    ('APP_RESET.call', '48 8D 54 24 20 88 44 24 28 48 8B CB E8', 954325, ('call', 12, 996256)),
    ('RES_TABLE.glob', '48 8D 1D ?? ?? ?? ?? 48 8B C3 4C 8D 3D ?? ?? ?? ?? 0F B6 0D', 996870, ('glob', 3, 7, 49739680)),
    ('RES_ID_RENDER.glob', '0F B6 0D ?? ?? ?? ?? 66 90 4C 8D 35 ?? ?? ?? ?? 38 48 04 74 1E', 996887, ('glob', 3, 7, 68427468)),
    ('RES_ID_OUTPUT.glob', '0F B6 0D ?? ?? ?? ?? 0F 1F 40 00 38 48 04 74 21', 997045, ('glob', 3, 7, 68427469)),
    ('RES_ID_WINDOW.glob', '0F B6 0D ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 48 8B C3 48 8D 2D', 20982510, ('glob', 3, 7, 68427470)),
    ('RES_OPTION_TO_ID.glob', '48 8D 0D ?? ?? ?? ?? 44 0F B6 04 08 48 8D 05 ?? ?? ?? ?? 48 8B D0', 8289851, ('glob', 3, 7, 35493840)),
    ('RES_AVAIL.glob', '80 3D ?? ?? ?? ?? 01 48 8D 3D ?? ?? ?? ?? 75 69 66 0F 6F 05 01 5E 1A 02', 8287143, ('glob', 2, 7, 51070648)),
    ('RENDER_SIZE.store', '45 89 85 ?? ?? ?? ?? 41 89 95 ?? ?? ?? ?? 33 D2 41 B8 ?? ?? ?? ?? 48 8D 4D 50', 996988, None),
    ('SWAP_RESIZE.site', '89 75 B0 48 8D 55 B0 44 89 75 B4 48 8B CB', 23190087, None),
    ('UI_LAYOUT_RN.body', '44 0F B6 A1 ?? ?? ?? ?? 41 8B 86 ?? ?? ?? ?? 41 83 E4 7F 0F BA F0 1F', 29890939, ('func', 75, 29890864)),
    ('UI_LAYOUT_DRAW.call', '48 8B D5 48 89 5C 24 58 48 8B CE E8', 29891866, ('call', 11, 29330752)),
    ('UI_BEGIN2D.body', '48 B8 13 00 00 00 00 00 00 10 48 89 5C 24 20', 29596644, ('func', 20, 29596624)),
    ('RT_CLEAR.body', 'F3 0F 10 84 24 ?? ?? ?? ?? 48 8D 81 ?? ?? ?? ?? F3 0F 11 44 24 38', 23268281, ('func', 41, 23268240)),
    ('RT_COPY.call', '49 8B 4F 18 4C 8B C8 45 33 C0 48 C7 44 24 20 ?? ?? ?? ?? 33 D2 E8', 28086511, ('call', 21, 23264528)),
    ('AFTER_NODE.call', '48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ?? 80 BB ?? ?? ?? ?? 00 74 6C 44 8B 8B', 900976, ('call', 7, 952672)),
    ('CHECKSKIP_BEGIN.body', '41 8B 90 ?? ?? ?? ?? 45 8B 98 ?? ?? ?? ?? 41 C1 EB 1F 45 89 9C 90', 26790954, ('func', 26, 26790928)),
    ('CHECKSKIP_END.body', '41 8B 88 ?? ?? ?? ?? FF C9 41 8B 94 88 ?? ?? ?? ?? 41 89 88', 26792647, ('func', 7, 26792640)),
    ('BEGIN_SCENE.body', '83 BF ?? ?? ?? ?? 00 0F 8C ?? ?? ?? ?? 80 79 38 06 72 50 48 8B 4F 18', 28081306, ('func', 58, 28081248)),
    ('END_SCENE.body', '44 39 99 ?? ?? ?? ?? 0F 8C ?? ?? ?? ?? 4D 85 C9 0F 84 ?? ?? ?? ?? 44 8B 47 18', 28083891, ('func', 99, 28083792)),
    ('CLEAR_SCENE.body', '41 8B 4E 28 F6 C1 01 74 07 B0 01 E9', 28084206, ('func', 78, 28084128)),
    ('HDR_OUTPUT.body', '44 8B 93 ?? ?? ?? ?? 0F B6 81 ?? ?? ?? ?? 41 0F BA F2 1F 44 03 D0', 26833554, ('func', 50, 26833504)),
    ('HDR_OUTPUT.pop', '49 63 8E ?? ?? ?? ?? 8D 41 FF 41 89 86 ?? ?? ?? ?? 85 C9 7E 22', 26837210, None),
    ('RT_PUSH.body', '8B 41 08 49 8B D8 4C 63 71 0C FF C8 49 63 E9', 23374458, ('func', 26, 23374432)),
    ('UI_FIT.body', '66 44 0F 6E 05 BB FB DC 02 45 0F 5B C0 66 0F 6E 05 B3 FB DC 02', 20390656, ('func', 80, 20390576)),
    ('CMD_TABLE.glob', '4C 8D 2D ?? ?? ?? ?? 48 89 74 24 78 4C 89 64 24 70', 23269930, ('glob', 3, 7, 43022160)),
    ('CMD_DISPATCH.loop', '0F B7 01 48 8D 55 E7 48 8B CB 41 FF 54 C5 00', 23270048, None),
    ('CMD_CALLBACK.body', '48 8B 81 ?? ?? ?? ?? 49 C1 E1 20 4D 0B C8 48 89 4C 24 28', 23392494, ('func', 46, 23392448)),
    ('CMD_FLUSH_BATCH.body', '8B B1 ?? ?? ?? ?? 48 8B D9 33 ED C7 44 24 3C ?? ?? ?? ?? 48 8B 83', 23304035, ('func', 35, 23304000)),
    ('CMD_KICK.body', '44 8B B1 ?? ?? ?? ?? 49 3B F6 0F 83 ?? ?? ?? ?? 48 8D 54 24 50', 23268887, ('func', 39, 23268848)),
    ('RT_COPY_IMPL.body', '3B 53 40 0F 85 ?? ?? ?? ?? 8B 43 5C 41 39 46 5C', 23307652, ('func', 260, 23307392)),
    ('RES_TRANSITION.body', '41 8B 00 41 8B D9 49 8B F8 44 3B C8 74 39', 23297770, ('func', 10, 23297760)),
    ('G_DEVICE.glob', '48 8B 1D ?? ?? ?? ?? 48 8D 50 10 48 8B CB E8 ?? ?? ?? ?? 48 8B CB', 23234545, ('glob', 3, 7, 51091456)),
    ('UI_PROVIDER.call', '4D 8B 52 20 41 8B D4 48 8B CE 4D 8B 1A E8', 29891393, None),
    ('SL_WRAPPER.glob', '48 8D 05 ?? ?? ?? ?? 48 83 C4 30 5B C3 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 3D ?? ?? ?? ?? FF 75 DE 33 D2 41 B8 ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? E8', 21040763, ('glob', 3, 7, 68666848)),
    ('SL_DLSS_STEP.jitter', 'F3 0F 10 86 ?? ?? ?? ?? 0F 11 49 30 48 8B 40 40', 21029875, ('func', 291, 21029584)),
    ('SL_DLSS_STEP.queue', '48 8B 83 ?? ?? ?? ?? 49 C1 E8 20 C7 00 ?? ?? ?? ?? 48 8B 93', 21030537, None),
    ('SL_DLSS_STATE.glob', '8B 0D ?? ?? ?? ?? 85 C9 74 17 83 F9 01 74 09 48 8D 0D', 21030572, ('glob', 2, 6, 68455484)),
    ('SL_COUNTDOWN.glob', '83 3D ?? ?? ?? ?? 00 0F 8F ?? ?? ?? ?? 48 89 B4 24 ?? ?? ?? ?? E8 ?? ?? ?? ?? 0F B6 58 10', 21032457, ('glob', 2, 7, 68444852)),
    ('SL_RESET.glob', '80 3D ?? ?? ?? ?? 00 74 11 C6 05 ?? ?? ?? ?? 00 C7 05 ?? ?? ?? ?? ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 00', 21032879, ('glob', 2, 7, 49789468)),
    ('SL_SET_OPTIONS.site', '4C 8B 80 ?? ?? ?? ?? 48 8D 58 18 48 8B D3 44 89 78 38', 21034693, ('func', 1669, 21033024)),
    ('SL_FREE_RESOURCES.site', '48 8B 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 33 C9 FF D0 8B C8', 21043420, ('func', 44, 21043376)),
    ('SL_FRAME_TOKEN.site', '48 8B 98 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 D2 48 8D 88 ?? ?? ?? ?? FF D3 8B C8 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8', 21024727, ('func', 471, 21024256)),
    ('VIEW_SETUP.call', '4C 8B CD 45 8B C4 49 8B D6 49 8B CF E8', 740200, ('call', 12, 26797888)),
    ('VIEW_SETUP.dlss_jitter', '8B 8E ?? ?? ?? ?? 3B C8 76 08 89 9E ?? ?? ?? ?? 8B CB FF C1', 26804713, ('func', 6825, 26797888)),
    ('VIEW_SETUP.counter', '8B 15 ?? ?? ?? ?? 83 E2 07 48 8B C8 E8 ?? ?? ?? ?? FF 05 ?? ?? ?? ?? 49 8B CC', 26805215, ('glob', 2, 6, 68469432)),
    ('JITTER_RECORD.body', '8B 02 4C 8B C2 89 81 ?? ?? ?? ?? 48 8B D9 8B 42 04', 26877542, ('func', 6, 26877536)),
    ('JITTER_VIEWDATA.body', '4C 8B C2 48 8B F9 48 81 C1 ?? ?? ?? ?? 48 8B DA', 26877354, ('func', 10, 26877344)),
    ('PREVCAM_SHIFT.site', '48 8D 87 ?? ?? ?? ?? F6 86 ?? ?? ?? ?? 02 0F 84 ?? ?? ?? ?? 48 8D 8E ?? ?? ?? ?? 48 8B D1', 27240138, ('func', 5994, 27234144)),
    ('PREVCAM_STORE.site', '83 8E ?? ?? ?? ?? 02 48 8D 86 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? BA ?? ?? ?? ?? 0F 10 01', 27241016, ('func', 6872, 27234144)),
    ('GPUCULL_UPDATE.call', '44 0F B6 C3 48 8B D6 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9', 8274764, ('call', 7, 8265440)),
    ('GPUCULL_INST.glob', '48 8B 0D ?? ?? ?? ?? 48 85 C9 74 0C 44 0F B6 C3', 8274752, ('glob', 3, 7, 51314896)),
    ('GPUCULL_ENABLE.glob', '41 0F B6 C2 45 84 C0 0F 45 C8 84 C9 0F 95 05', 8265584, ('glob', 15, 19, 49678784)),
    ('GPUCULL_SNAPSHOT.glob', '48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? 48 89 15 ?? ?? ?? ?? 48 85 D2', 8264755, ('glob', 3, 7, 68425200)),
    ('GPUCULL_BEGIN.call', '4C 39 3D ?? ?? ?? ?? 74 15 44 38 3D ?? ?? ?? ?? 74 0C 48 8B 0D ?? ?? ?? ?? E8', 900077, ('call', 25, 30214896)),
    ('GPUCULL_READBACK.body', '44 8B 81 ?? ?? ?? ?? 49 BA AB AA AA AA AA AA AA AA', 30214933, ('func', 37, 30214896)),
    ('CULL_OBJECT.body', '48 89 AC 24 ?? ?? ?? ?? 48 81 C1 ?? ?? ?? ?? 48 89 74 24 70', 26526765, ('func', 45, 26526720)),
    ('GPUCULL_TEST.call', '48 8B D7 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 33 4D 85 E4', 26527324, ('call', 10, 26527440)),
    ('GPUCULL_REGISTER.body', '48 8D 54 24 20 C7 44 24 2C ?? ?? ?? ?? 48 8B C8', 30216405, ('func', 37, 30216368)),
    ('GPUCULL_CTX.glob', '48 8B 35 ?? ?? ?? ?? F3 44 0F 10 1D ?? ?? ?? ?? F3 44 0F 10 15', 29804452, ('glob', 3, 7, 51292640)),
    ('SSAO_RN.body', '48 89 BD ?? ?? ?? ?? C6 44 24 20 01 44 8B CB 4D 8B C7', 29804179, ('func', 195, 29803984)),
    ('GPUCULL_FRUSTUM.call', '44 8B 85 ?? ?? ?? ?? 41 D1 E8 41 80 E0 01 44 8D 4A 02 48 8D 95 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B BE', 29804681, ('call', 32, 23422832)),
    ('GPUCULL_DISPATCH.call', '48 8B D0 49 8B CD E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 85 C0', 29805699, ('call', 6, 29801872)),
    ('GPUCULL_DRAWCOUNT.glob', '48 FF 05 ?? ?? ?? ?? 49 8B 04 24 B2 01 49 8B CC', 29805733, ('glob', 3, 7, 68687016)),
    ('VELOCITY_CAM.prev', 'BA ?? ?? ?? ?? B9 ?? ?? ?? ?? 85 C0 41 0F 28 D9 0F 45 CA 48 8D 54 24 60', 29243712, ('func', 576, 29243136)),
    ('VELOCITY_ACC.upload', '48 8B 7A 30 4C 8D 41 30 8B 59 70 48 8B F2', 24698100, ('func', 20, 24698080)),
    ('EFFLIST_BUILD.call', '4D 8B CD 4D 8B C6 33 D2 49 8B 8C CD ?? ?? ?? ?? E8', 27257021, ('call', 16, 29119280)),
    ('EFFLIST_BEGIN.call1', '48 8B 4D 80 4C 8B C6 48 8B 44 24 60 48 05 ?? ?? ?? ?? 4C 89 6C 24 20 48 85 C9 4C 8D 89 ?? ?? ?? ?? 48 8B CF 4C 0F 44 C8 E8', 29120667, ('call', 40, 22816816)),
    ('EFFLIST_BEGIN.call2', '4D 8D 8D ?? ?? ?? ?? 49 8B CE 4C 0F 44 C8 48 8B 45 80 48 89 44 24 20 E8', 29122363, ('call', 23, 22816816)),
    ('EFFLIST_END.call1', '49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 8B 47 44', 29120789, ('call', 13, 22818544)),
    ('EFFLIST_END.call2', '49 8B 4D 18 48 85 C9 74 21 49 8D 55 40 E8 ?? ?? ?? ?? 49 8B 4D 18 83 41 08 FF 75 06 48 8B 01 FF 50 18 49 C7 45 18 ?? ?? ?? ?? 41 8B 46 44', 29122477, ('call', 13, 22818544)),
    ('EFFLIST_BEGIN.body', '8B 47 44 33 D2 FF C0 F7 77 40 8B EA 48 69 DD', 22816917, ('func', 101, 22816816)),
    ('EFFLIST_END.body', '83 BE ?? ?? ?? ?? 01 C6 86 ?? ?? ?? ?? 01 44 89 7E 48 75 04', 22819203, ('func', 659, 22818544)),
    ('EFFLIST_DRAW.body', '44 8B 61 4C 4D 8B E9 48 8B F9 44 3B 61 40', 22819271, ('func', 23, 22819248)),
    ('EFFLIST_DRAW.call', '4C 89 74 24 28 48 89 44 24 20 E8 ?? ?? ?? ?? 48 8B 05', 29322894, ('call', 10, 22819248)),
    ('OLDEFFECT_RN.body', '4C 8B BA ?? ?? ?? ?? 0F B6 B9 ?? ?? ?? ?? 83 E7 7F 4C 89 7D 88', 29672406, ('func', 70, 29672336)),
    ('TONEMAP_CTX.glob', '48 8B 05 ?? ?? ?? ?? 48 89 85 ?? ?? ?? ?? F3 44 0F 10 48 18', 29839845, ('glob', 3, 7, 51291896)),
    ('EXPO_SET.call', '48 8B 4C 24 78 48 85 C9 74 08 48 8B D0 E8', 26801131, ('call', 13, 26877888)),
    ('EXPO_INPUT.call', '48 8B 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B C0 41 8B D6 49 8B CC', 29854284, ('call', 7, 22619216)),
    ('EXPO_WRITEBACK.call', '48 8B 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 48 3B F0', 29860745, ('call', 7, 22619216)),
    ('POSTAPPLY.body', '85 F6 74 2D 90 8B D3 49 8B CE E8 ?? ?? ?? ?? 48 85 C0', 29860427, ('func', 21083, 29839344)),
    ('FOG_RN.body', '4C 8B AF ?? ?? ?? ?? 4D 85 ED 75 22 48 8B 97 ?? ?? ?? ?? 48 8B CE', 26829019, ('func', 3307, 26825712)),
    ('FOG_SWAP.site', '49 8B 4E 60 49 8B 46 68 49 89 46 60 49 89 4E 68', 26832381, None),
    ('HAIR_STEP.call', '4C 8D 8D ?? ?? ?? ?? F3 41 0F 10 94 24 ?? ?? ?? ?? 49 8B D7 49 8B CC E8', 26801755, ('call', 23, 29184544)),
    ('HAIR_STEP.body', 'F3 44 0F 59 0D ?? ?? ?? ?? 0F 29 74 24 70 0F 29 7C 24 60', 29184623, ('func', 79, 29184544)),
    ('SHADOW_FIT.call', '48 8B 8C C1 ?? ?? ?? ?? 89 54 24 20 48 8B D6 E8', 27248745, ('call', 15, 29084000)),
    ('SHADOW_FIT.vcall', '48 8B 0B 48 8B 01 FF 50 48 48 8D 7B 18 48 8B 47 08', 29090527, None),
    ('SHADOW_RECV.body', '45 8B C3 48 8D 55 B0 48 8B CE E8 ?? ?? ?? ?? 45 84 BE', 25257180, ('func', 3468, 25253712)),
    ('CLOUD_TARGETS.call', '4C 8D 4D F0 4C 8D 45 F8 49 8B D5 49 8B CF E8', 26911817, ('call', 14, 26903888)),
    ('CLOUD_DRAW.call', '48 89 44 24 20 44 8B C6 49 8B D5 49 8B CE E8', 26912036, ('call', 14, 29287312)),
    ('CLOUD_CAM.call', '41 B0 01 41 0F B6 D0 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 41 0F 28 45 00', 29288238, ('call', 14, 23704880)),
    ('CAM_MGR.glob', '48 8B 1D ?? ?? ?? ?? 0F B6 F9 48 8B 83 ?? ?? ?? ?? 48 39 83 ?? ?? ?? ?? 74 21', 14826842, ('glob', 3, 7, 51481424)),
    ('CAM_MODE_UPDATE.site', '48 8B 03 49 8B D6 48 8B CB FF 50 18 84 C0', 14823579, None),
    ('AIM_INPUT.call', '48 8B D7 48 8B CB E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 4C 8D 43 10', 4937314, ('call', 6, 4941920)),
    ('AIM_INPUT.pitch', 'F3 0F 58 8F ?? ?? ?? ?? F3 0F 11 8F ?? ?? ?? ?? EB 09 F3 44 0F 10 05', 4944614, ('func', 2694, 4941920)),
    ('FREE_INPUT.add', 'F3 44 0F 58 8F ?? ?? ?? ?? F3 44 0F 11 8F ?? ?? ?? ?? F3 44 0F 58 87', 5018814, ('func', 2878, 5015936)),
    ('MODEL_REG.cull', '48 8D 45 C0 4C 8B CB 48 89 44 24 20 49 8B D4 E8', 26519479, ('call', 15, 26526720)),
    ('CASTER_TEST.site', '4C 8D 45 C4 49 8B C9 48 8D 95 ?? ?? ?? ?? 41 FF 91 ?? ?? ?? ?? 44 8B F0 41 83 E6 01 49 83 7F 38 00', 26521070, None),
    ('CASTER_PICK.body', '8B 91 ?? ?? ?? ?? FF 50 70 8B 93 ?? ?? ?? ?? 48 8B CB 48 89 83', 29476130, ('func', 18, 29476112)),
    ('CASTER_TEST.body', '85 B7 ?? ?? ?? ?? 76 5C 8B CB 8B C3 48 C1 E0 06', 30196817, ('func', 129, 30196688)),
    ('CASTER_CASCADE.call', 'F3 0F 11 44 24 20 49 8B D5 E8 ?? ?? ?? ?? 85 C0', 30196857, ('call', 9, 25245920)),
    ('BAKED_SETUP.call', '48 8B 52 08 48 8B CB E8 ?? ?? ?? ?? 48 8B 83 ?? ?? ?? ?? 48 85 C0', 29338763, ('call', 7, 30022128)),
    ('BAKED_CASCADE.site', '8B 95 ?? ?? ?? ?? 41 85 97 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 8B 85 ?? ?? ?? ?? 85 C0 74 17', 29339252, None),
    ('BAKED_DRAW.call', '48 8D 95 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90', 29339443, ('call', 10, 30022752)),
    ('CASCADE_MTX_STEP.body', '48 8D 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 48 89 44 24 28 48 89 54 24 20', 30195735, ('func', 71, 30195664)),
    ('CASCADE_MATRIX.call', '48 8B D3 48 89 5C 24 70 49 8B CD E8', 30206329, ('call', 11, 25440544)),
    ('CASCADE_MATRIX.each', '48 8D 14 31 49 69 CA ?? ?? ?? ?? 48 03 CB E8 ?? ?? ?? ?? FF C7', 25440634, ('call', 14, 25416192)),
    ('CASTER_BOUNDS.body', 'F0 44 0F B1 09 89 44 24 08 F3 0F 10 44 24 08', 25245548, ('func', 12, 25245536)),
    ('FREEZE_OBJ.glob', '48 8B 05 ?? ?? ?? ?? 48 85 C0 74 13 44 38 60 20', 8275438, ('glob', 3, 7, 51312568)),
    ('FREEZE_CB.body', '80 7A 20 00 4C 8B CA 4C 8B C1 74 2C 48 81 C1', 8262212, ('func', 4, 8262208)),
    ('SHADOW_CACHE.slot', '48 69 D8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 03 D8 48 89 9D', 29341847, ('glob', 10, 14, 68412736)),
    ('SHADOW_CACHE.step', '48 8B CF FF D0 48 8B CF E8 ?? ?? ?? ?? 8B 87 ?? ?? ?? ?? 89 83', 29341989, ('call', 8, 30195664)),
    ('SHADOW_CACHE.decide', '41 38 B7 ?? ?? ?? ?? 75 07 45 89 87 ?? ?? ?? ?? 41 8B BD ?? ?? ?? ?? 33 DB', 30206402, ('func', 130, 30206272)),
    ('SHADOW_CACHE.entry', '89 5C 24 28 4D 8B C4 48 89 44 24 20 E8', 30206614, ('call', 12, 30207088)),
    ('FREEZE_DRAW.call', '48 8B 95 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 8B D8 44 89 B7 ?? ?? ?? ?? 85 C0', 29342835, ('call', 10, 29172816)),
    ('NORMAL_DRAW.call', '48 8B 95 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 8B D8 44 89 B7 ?? ?? ?? ?? 48 8B 8D', 29343423, ('call', 10, 29172816)),
    ('STATIC_CASTER.flagA', '80 3D ?? ?? ?? ?? 00 74 0C 41 80 BD ?? ?? ?? ?? 00 40 0F 94 C7', 26405935, ('glob', 2, 7, 49678737)),
    ('STATIC_CASTER.flagB', '80 3D ?? ?? ?? ?? 00 B9 ?? ?? ?? ?? 0F 45 F9 EB 02 33 C9 40 88 BD', 26405977, ('glob', 2, 7, 51291699)),
    ('STATIC_CASTER.list', '80 B8 ?? ?? ?? ?? 00 74 40 48 8B 07 F3 0F 10 80', 26522807, None),
    ('MOVEINTERACT_UPDATE.body', 'F3 41 0F 10 71 40 F3 41 0F 5C 71 44 0F 2F FE 0F 83 ?? ?? ?? ??', 6967847, ('func', 231, 6967616)),
    ('MOVEINTERACT_UPDATE.elapsed', 'F3 0F 10 6E 08 48 8B 44 24 60 F3 0F 58 68 44 F3 0F 11 68 44', 6968431, ('func', 815, 6967616)),
    ('MOVEINTERACT_UPDATE.call', '48 83 F9 0A 75 ?? 48 8D 1D ?? ?? ?? ?? 48 89 5D 10 48 8D 05 ?? ?? ?? ?? 48 89 45 10 48 8D 4D 10 E8 ?? ?? ?? ??', 7498272, ('call', 32, 6967616)),
    ('MOVEINTERACT_DATA.call', '33 C0 48 89 44 24 60 48 89 44 24 68 48 8D 54 24 60 48 8B CF E8 ?? ?? ?? ?? 90 33 C0 48 89 45 90 48 89 45 98 48 8D 55 90 48 8B CF E8', 6967703, ('call', 20, 5614992)),
    ('MOVE_TIMESTEP.build', '48 8B 12 48 8B 02 49 8B 0E F3 0F 10 81 ?? ?? ?? ?? F3 0F 58 40 14 48 89 55 C0', 7196752, ('func', 96, 7196656)),
    ('LADDER_UPDATE.rung', '0F 28 F7 F3 41 0F 5C B6 ?? ?? ?? ?? 0F 28 C6 F3 0F 10 15 ?? ?? ?? ?? F3 0F 5E C2 F3 0F 2C C0', 6970051, ('func', 1395, 6968656)),
]

# name, RTTI type name, vtable slot, expected function rva
RTTI = [
    ('RTTI.FrameKickNode.slot1', '.?AVCKatanaEndRegisterPrimitive3DViewTaskNode@kids_katana@@', 1, 737344),
    ('RTTI.FrameSyncNode.slot1', '.?AVCKatanaFrameSyncTaskNode@kids_katana@@', 1, 738448),
    ('RTTI.ViewSettingRN.slot1', '.?AVCKatanaViewSettingRenderNode@kids_katana@@', 1, 739552),
    ('RTTI.Renderer.slot3', '.?AVCDX12KatanaRenderer@kids_katana@@', 3, 21132192),
    ('RTTI.Renderer.slot28', '.?AVCDX12KatanaRenderer@kids_katana@@', 28, 899888),
    ('RTTI.Renderer.slot66', '.?AVCDX12KatanaRenderer@kids_katana@@', 66, 901344),
    ('RTTI.Renderer.slot67', '.?AVCDX12KatanaRenderer@kids_katana@@', 67, 901456),
    ('RTTI.Renderer.slot29', '.?AVCDX12KatanaRenderer@kids_katana@@', 29, 900496),
    ('RTTI.Renderer.slot30', '.?AVCDX12KatanaRenderer@kids_katana@@', 30, 27187424),
    ('RTTI.Renderer.slot58', '.?AVCDX12KatanaRenderer@kids_katana@@', 58, 25862064),
    ('RTTI.PreUpdateWorker.slot2', '.?AVPreUpdateTaskWorker@CApplication@@', 2, 954432),
    ('RTTI.DX12App.slot6', '.?AVCDX12Application@@', 6, 20982816),
    ('RTTI.VelocityAccessory.slot3', '.?AVCVelocityAccessory@ktgl@@', 3, 24698080),
    ('RTTI.VelocityAccessory.slot9', '.?AVCVelocityAccessory@ktgl@@', 9, 24698480),
    ('RTTI.ShadowFitNode.slot1', '.?AVCKatanaEndRegisterLightAndBeginRegisterPrimitive3DViewTaskNode@kids_katana@@', 1, 737136),
    ('RTTI.CameraModeAim.slot3', '.?AVCCameraModeAim@@', 3, 4937056),
    ('RTTI.CameraModeAim.slot7', '.?AVCCameraModeAim@@', 7, 1528544),
    ('RTTI.CameraModeFree.slot3', '.?AVCCameraModeFree@@', 3, 5015936),
    ('RTTI.CameraModeFree.slot7', '.?AVCCameraModeFree@@', 7, 800960),
    ('RTTI.ReticlePart.slot4', '.?AVLayoutReticlePart@menu@ui@@', 4, 16438320),
]

# reference patterns from Lyall's WoLongFix (MIT), confirmed on this build; not hooks of this mod
REF = [
    ('WoLongFix.FOV_Global', 'D1 ?? F3 0F ?? ?? ?? ?? C7 ?? ?? ?? 02 00 00 00 A8 01 74 ??', 23705609),
    ('WoLongFix.CameraDataManager', '48 8B ?? ?? 48 8B ?? ?? 48 ?? ?? 74 ?? 0F ?? ?? 00 48 8B ?? 80 ?? ?? 00 74 ?? 48 83 ?? ?? 48 ?? ?? 75 ?? 48 8B ?? ?? ?? ?? ??', 996095),
    ('WoLongFix.CurrentResolution', '89 ?? ?? ?? ?? ?? 44 88 ?? ?? ?? ?? ?? 44 88 ?? ?? ?? ?? ?? C7 ?? ?? ?? ?? ?? E8 03 00 00', 21033910),
]


def compile_pat(p):
    return re.compile(b"(?s)(?=(" + b"".join(b"." if t in ("??", "?") else re.escape(bytes([int(t, 16)])) for t in p.split()) + b"))")


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    path = os.path.abspath(path)
    data = open(path, "rb").read()
    sha = hashlib.sha256(data).hexdigest()
    pe = pefile.PE(data=data, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
    ver = "?"
    if getattr(pe, "VS_FIXEDFILEINFO", None):
        f = pe.VS_FIXEDFILEINFO[0]
        ver = "%d.%d.%d.%d" % (f.FileVersionMS >> 16, f.FileVersionMS & 0xFFFF, f.FileVersionLS >> 16, f.FileVersionLS & 0xFFFF)
    base = pe.OPTIONAL_HEADER.ImageBase
    print("file    :", path)
    print("version :", ver, "(map written against %s)" % MAP_VERSION)
    print("sha256  :", sha)
    if sha == MAP_SHA256_ORIGINAL:
        print("NOTE    : this is the original SteamStub exe. Its .text is encrypted; expect 0 matches.")
    elif sha == MAP_SHA256_ANALYSIS:
        print("NOTE    : this is the analysis copy the map was written against.")
    else:
        print("NOTE    : not the file the map was written against; address checks may differ.")

    secs = []
    for s in pe.sections:
        name = s.Name.rstrip(b"\0").decode(errors="replace")
        ex = bool(s.Characteristics & 0x20000000)
        blob = data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData]
        if ex:
            c = collections.Counter(blob[:1 << 22]); n = max(1, min(len(blob), 1 << 22))
            ent = -sum(v / n * math.log2(v / n) for v in c.values())
            print("exec section %-8s rva %08x size %08x entropy %.2f%s" % (name, s.VirtualAddress, len(blob), ent, "  (looks encrypted or packed)" if ent > 7.5 else ""))
            secs.append((s.VirtualAddress, blob))

    def rd(rva, n):
        for s in pe.sections:
            if s.VirtualAddress <= rva < s.VirtualAddress + s.SizeOfRawData:
                o = s.PointerToRawData + rva - s.VirtualAddress
                return data[o:o + n]
        return b"\0" * n

    def scan(pat):
        rx = compile_pat(pat); out = []
        for va, blob in secs:
            out += [va + m.start() for m in rx.finditer(blob)]
        return out

    bad = 0
    print()
    print("%-28s %5s  %-10s %s" % ("signature", "count", "match", "check"))
    for name, pat, exp, chk in SIGS:
        hits = scan(pat)
        note = ""
        ok = len(hits) == 1
        if ok:
            h = hits[0]
            if chk is None:
                note = "hook point exe+%x" % h
            elif chk[0] == "call":
                tgt = h + chk[1] + 5 + struct.unpack("<i", rd(h + chk[1] + 1, 4))[0]
                note = "call target exe+%x" % tgt
                if tgt != chk[2]: note += "  (map says exe+%x)" % chk[2]; ok = False
            elif chk[0] == "func":
                note = "function start exe+%x" % (h - chk[1])
                if h - chk[1] != chk[2]: note += "  (map says exe+%x)" % chk[2]; ok = False
            elif chk[0] == "glob":
                g = h + chk[2] + struct.unpack("<i", rd(h + chk[1], 4))[0]
                note = "global exe+%x" % g
                if g != chk[3]: note += "  (map says exe+%x)" % chk[3]; ok = False
            if h != exp: note += "  (match moved, map says exe+%x)" % exp; ok = False
        if not ok: bad += 1
        print("%-28s %5d  %-10s %s%s" % (name, len(hits), ("exe+%x" % hits[0]) if hits else "-", note, "" if ok else "   <-- FAIL"))

    print()
    print("%-28s %5s  %s" % ("RTTI vtable slot", "count", "function"))
    for name, tname, slot, exp in RTTI:
        cnt = 0; fn = None
        tb = tname.encode() + b"\0"
        offs = [m.start() for m in re.finditer(re.escape(tb), data)]
        tds = []
        for o in offs:
            for s in pe.sections:
                if s.PointerToRawData <= o < s.PointerToRawData + s.SizeOfRawData:
                    tds.append(s.VirtualAddress + o - s.PointerToRawData - 0x10)
        for td in tds:
            # complete object locator: signature 1, offset 0, cdOffset, pTypeDescriptor rva, pClassDescriptor rva, pSelf rva
            key = struct.pack("<I", td)
            for s in pe.sections:
                blob = data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData]
                i = blob.find(key)
                while i >= 0:
                    col = s.VirtualAddress + i - 12
                    if i >= 12 and i % 4 == 0 and blob[i - 12:i - 4] == struct.pack("<II", 1, 0) and blob[i + 8:i + 12] == struct.pack("<I", col):
                        ptr = struct.pack("<Q", base + col)
                        for s2 in pe.sections:
                            b2 = data[s2.PointerToRawData:s2.PointerToRawData + s2.SizeOfRawData]
                            j = b2.find(ptr)
                            while j >= 0:
                                if j % 8 == 0:
                                    vt = s2.VirtualAddress + j + 8
                                    fn = struct.unpack("<Q", rd(vt + slot * 8, 8))[0] - base
                                    cnt += 1
                                j = b2.find(ptr, j + 1)
                    i = blob.find(key, i + 1)
        ok = cnt == 1 and fn == exp
        if not ok: bad += 1
        print("%-28s %5d  %s%s" % (name, cnt, ("exe+%x" % fn) if fn is not None else "-", "" if ok else "  (map says exe+%x)   <-- FAIL" % exp))

    print()
    print("reference patterns (WoLongFix by Lyall, MIT; leads, not hooks of this mod)")
    for name, pat, exp in REF:
        hits = scan(pat)
        print("%-28s %5d  %s" % (name, len(hits), ", ".join("exe+%x" % h for h in hits[:4])))

    print()
    total = len(SIGS) + len(RTTI)
    print("RESULT: %d of %d rows pass%s" % (total - bad, total, "" if bad else " (every signature matches exactly once)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
