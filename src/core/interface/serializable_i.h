/*
 * 2026 Hvate
 * All rights reserved.
 *
 * serializable_i — 可序列化对象的接口：serialize / deserialize 读写一条完整记录，emit / absorb 只读写自身字段，用来嵌进别的记录。
 */
#ifndef __PLOUTUS_I_SERIALIZABLE_I__
#define __PLOUTUS_I_SERIALIZABLE_I__

#include "serializer_i.h"

#include <memory>
#include <type_traits>

namespace ploutus
{
    namespace i
    {
        class serializable_i
        {
            private:
                template <typename S>
                static S& _calc_ref(S& s)
                {
                    static_assert(std::is_base_of<serializer_i, S>::value || std::is_base_of<deserializer_i, S>::value, "Must be a serializer or desializer");
                    return s;
                }

                template <typename S>
                static S& _calc_ref(std::shared_ptr<S>& s)
                {
                    return _calc_ref(*s);
                }

            public:
                virtual ~serializable_i() { }
                template <typename S>
                S& serialize(S& s) const
                {
                    do_serialize(_calc_ref(s));
                    return s;
                }

                template <typename D>
                D& deserialize(D& d)
                {
                    do_deserialize(_calc_ref(d));
                    return d;
                }

                template <typename S>
                S& emit(S& s) const
                {
                    do_emit(_calc_ref(s));
                    return s;
                }

                template <typename D>
                D& absorb(D& d)
                {
                    do_absorb(_calc_ref(d));
                    return d;
                }

            private:
                virtual void do_absorb(deserializer_i& d) = 0;
                virtual void do_deserialize(deserializer_i& d);
                virtual void do_emit(serializer_i& s) const = 0;
                virtual void do_serialize(serializer_i& s) const;
        };
    }
}
#endif
