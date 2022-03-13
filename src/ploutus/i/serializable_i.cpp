/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/

#include "serializable_i.h"

using namespace ploutus::i;

void serializable_i::do_serialize(serializer_i & srlz) const
{
    srlz.prepare()
        .emit(*this)
        .commit();
}

void serializable_i::do_deserialize(deserializer_i & drlz)
{
    drlz.refresh()
        .absorb(*this)
        .finish();
}
