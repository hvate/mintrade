/*
 * Copyrights (c) 2016 Zhenyu Wu
 * All rights reserved.
 */

#ifndef __ZMQ_DIE_H__
#define __ZMQ_DIE_H__

namespace zmq
{
    void die_on_error(int x, char const *context);
    void *die_on_nullptr(void * ptr, char const * context);
}

#endif
