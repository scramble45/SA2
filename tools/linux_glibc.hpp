#pragma once
#include <features.h>

// Keep the established x86-64 libm ABI when packaging on glibc 2.43+.
// Ubuntu 24.04 does not provide the newer default versions of these functions.
#if defined(__GLIBC__) && defined(__x86_64__) && !defined(__ILP32__)
asm(".symver asinf,asinf@GLIBC_2.2.5");
asm(".symver acosf,acosf@GLIBC_2.2.5");
asm(".symver atan2f,atan2f@GLIBC_2.2.5");
asm(".symver remainderf,remainderf@GLIBC_2.2.5");
asm(".symver sqrtf,sqrtf@GLIBC_2.2.5");
#endif
