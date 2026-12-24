// RE_APPIMAGE: glibc 2.43 has new versions of these functions, and a program linked against it starts with no older glibc.
// These definitions stand in front of the library's and call the versions that every glibc has. Hidden: exported, they
// would also answer the old_ calls, which then jump to themselves for ever.
#ifdef RE_APPIMAGE
#ifdef __x86_64__   // the first version of each
#define OLDEST "GLIBC_2.2.5"
#else
#define OLDEST "GLIBC_2.0"
#endif
#define OLD1(type, name) \
    __asm__(".symver old_" #name "," #name "@" OLDEST); \
    type old_##name(type x); \
    __attribute__((visibility("hidden"))) type name(type x) { return old_##name(x); }
#define OLD2(type, name) \
    __asm__(".symver old_" #name "," #name "@" OLDEST); \
    type old_##name(type x, type y); \
    __attribute__((visibility("hidden"))) type name(type x, type y) { return old_##name(x, y); }

OLD1(float, acosf)
OLD1(float, asinf)
OLD1(float, sqrtf)
OLD1(float, log10f)
OLD2(float, atan2f)
OLD2(float, fmodf)
OLD2(double, fmod)
#endif
