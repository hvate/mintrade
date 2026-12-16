/*
 * 2026 Hvate
 * All rights reserved.
 *
 * serializer_i / deserializer_i 实现 — 记录开始、结束的默认空实现；读到末尾后不再调用派生类。
 */

#include "serializable_i.h"

using namespace ploutus::i;

serializer_i& serializer_i::prepare()
{
    do_prepare();
    return *this;
}

serializer_i& serializer_i::commit()
{
    do_commit();
    return *this;
}

serializer_i::~serializer_i()
{
}

void serializer_i::do_prepare()
{
}

void serializer_i::do_emit(const serializable_i& v)
{
    v.emit(*this);
}

void serializer_i::do_commit()
{
}

deserializer_i& deserializer_i::refresh()
{
    if (!is_end()) do_refresh();
    return *this;
}

void deserializer_i::do_refresh()
{
}

void deserializer_i::do_absorb(serializable_i& v)
{
    if (!is_end()) v.absorb(*this);
}

void deserializer_i::do_finish()
{
}

deserializer_i& deserializer_i::finish()
{
    if (!is_end()) do_finish();
    return *this;
}

bool deserializer_i::is_end()
{
    return false;
}

deserializer_i::~deserializer_i()
{
}
