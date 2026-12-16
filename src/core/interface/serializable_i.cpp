/*
 * 2026 Hvate
 * All rights reserved.
 *
 * serializable_i 实现 — 默认的整条记录读写：开始记录、读写字段、结束记录。
 */

#include "serializable_i.h"

using namespace ploutus::i;

void serializable_i::do_serialize(serializer_i& srlz) const
{
    srlz.prepare()
        .emit(*this)
        .commit();
}

void serializable_i::do_deserialize(deserializer_i& drlz)
{
    drlz.refresh()
        .absorb(*this)
        .finish();
}
