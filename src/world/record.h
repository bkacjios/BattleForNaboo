// References between the records of a level file.
#pragma once
#include "re/hook.h"
#include <stddef.h>

// Something that a record names: in the file, its offset from the record's start (0 = nothing). The original's loader makes pointers of
// these offsets in place, and so does a 32-bit build; where a pointer is larger than the offset, the offset stays and Record_At makes
// the pointer. The rest of a record is the same everywhere, so its other offsets, which the game uses as they are, always hold.
enum { RECORD_POINTERS = sizeof(void*) == 4 };
typedef u32 RecordRef;
static inline void* Record_At(const void* record, RecordRef ref)
{
    if (RECORD_POINTERS)
        return (void*)(uintptr_t)ref;
    return ref == 0 ? NULL : (u8*)record + ref;
}
// The reference to `target`, which is in the same level file
static inline RecordRef Record_RefTo(const void* record, const void* target)
{
    if (RECORD_POINTERS)
        return (RecordRef)(uintptr_t)target;
    return target == NULL ? 0 : (RecordRef)((const u8*)target - (const u8*)record);
}
