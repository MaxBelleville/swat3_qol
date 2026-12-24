#pragma once
// SWAT 3 address registry - GSM/GSA model and animation loading.
// Part of the registry included by shared/swat_symbols.h; add new
// findings to the family file they belong to (never inline an address).
// Details: notes/re/models/gsm-models.md (2026-12-24).
#include <stdint.h>

// ---- file magics (16-byte constants in .rdata, compared dword-wise) -------------------------
static const uintptr_t SWAT_G_GSM_MAGIC_ALT = 0x665af8;  // alternate magic the GSM loader accepts first (bytes c3ea076c990dd211872b0020afe636ee; format unknown)
static const uintptr_t SWAT_G_GSM_MAGIC = 0x665b08;  // GSM magic 72f6631e5e47d21187990020afe636ee
static const uintptr_t SWAT_G_GSA_MAGIC = 0x665760;  // GSA magic cfd009a82a1fd21187490020afe636ee

// ---- loaders -----------------------------------------------------------------------------------
// Both loaders fill a model/animation object from a stream (vtable +0x14 = read) and return
// nonzero on success. Version gates: GSM word 0x403..0x405 (minor|major<<8), GSA 0x401..0x402.
static const uintptr_t SWAT_FN_GSM_LOAD = 0x5779d0;  // GSkinMesh loader: magic/version, skeleton, assignments, positions, blended blob, UVs, vertices, triangles, groups, shared lists, textures, materials, grips, grippers; sorts triangle groups (qsort cmp 0x577860)
static const uintptr_t SWAT_FN_GSA_LOAD = 0x559ab0;  // GSkinAnimation loader: magic/version, framerate block (discarded), skeleton (bone count only kept), animated-bone list + index map, frames[]
static const uintptr_t SWAT_FN_GSM_SKELETON_PARSE = 0x573850;  // shared skeleton+bones section parse (GSM and GSA): skeletons (0x82 records at +0x94: name[0x80], id +0x80), bones (0x94 records at +0x50: name +0x00[20], parent +0x14, world +0x18, local +0x48, bind quat +0x78, bind pos +0x88), marks resource open
static const uintptr_t SWAT_FN_SKELETON_RESOURCE_CTOR = 0x5732d0;  // 0xa0-byte skeleton holder ctor (SWAT_VT_SKELETON_RESOURCE); loaders store it at model+0x64 / use for bone count
static const uintptr_t SWAT_FN_GSM_MATERIAL_PARSE = 0x5874f0;  // one material: id, name, maps (only first kept: +0x20 texture, +0x24 type), color floats x255 packed at +0x2c, opacity falloff -> +0x30, two-sided byte, 3 trailing floats
static const uintptr_t SWAT_FN_GSM_GRIP_PARSE = 0x5772d0;  // one grip/gripper (0x54 bytes): 12 floats at +0x00 (3x4 matrix+pos), name at +0x30 (0x20, file len unchecked), bone id int16 at +0x50
static const uintptr_t SWAT_FN_GSA_FRAME_PARSE = 0x559e70;  // one GSA frame: origin pos/quat, root-bone offsets, per-bone quats, events (v4.2; names <= 0x12a chars); 0x80004005 on short read
static const uintptr_t SWAT_FN_MATRIX_FROM_POS_QUAT = 0x5873c0;  // compose matrix from bone pos+quat (skeleton parse: local at record+0x48, world/bind copies at +0x6c/+0x78)
static const uintptr_t SWAT_FN_GSM_GROUP_CMP = 0x577860;  // qsort comparator for triangle groups (by first triangle)

// ---- globals -----------------------------------------------------------------------------------
static const uintptr_t SWAT_G_SKIN_MATERIALS_PTR = 0x6f83ac;  // current model materials array (set at end of GSM load; DAT_006f83ac)

// ---- error strings -----------------------------------------------------------------------------
static const uintptr_t SWAT_STR_GSM_LOAD_ERROR = 0x6b19d0;  // "Error during load of GSM file %s.  Version is older than required."
static const uintptr_t SWAT_STR_GSM_TOO_NEW = 0x6b19a0;  // "GSM file %s is more recent than the executable."
static const uintptr_t SWAT_STR_GSA_LOAD_ERROR = 0x6b1178;  // "Error during load of GSA file %s.  Version is older than required."
static const uintptr_t SWAT_STR_GSA_TOO_NEW = 0x6b1114;  // "GSA file %s is more recent than the executable.  You probably need ..."
static const uintptr_t SWAT_STR_SKIN_MATERIAL_INDEX = 0x6b1974;  // "Skin %s: Material index %d is out of range" (non-fatal check after load)
