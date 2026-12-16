/*
 * 2026 Hvate
 * All rights reserved.
 *
 * die — 致命错误处理的实现：打印 context 与 errno 后 exit(1)。
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

namespace zmq
{
    void* die_on_nullptr(void* ptr, char const* context)
    {
        if (!ptr) 
        {
            fprintf(stderr, "%s: errno is %d\n", context, errno);
            exit(1);
        }
        return ptr;
    }

    void die_on_error(int x, char const* context)
    {
        if (x < 0) 
        {
            fprintf(stderr, "%s: errno is %d\n", context, errno);
            exit(1);
        }
    }
}
