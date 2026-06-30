/*
 * 2026 Hvate
 * All rights reserved.
 *
 * optional_field_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_FIX_TYPES_OPTIONAL_FIELD_T__
#define __PLOUTUS_FIX_TYPES_OPTIONAL_FIELD_T__

#include <memory>

namespace ploutus
{
    namespace fix
    {
        namespace types
        {
            template<typename T>
            class optional_field_t
            {
                public:
                    void reset(T* value)
                    {
                        value_.reset(value);
                    }

                    T& operator*()
                    {
                        return *value_;
                    }

                    const T& operator*() const
                    {
                        return *value_;
                    }

                    T* operator->()
                    {
                        return value_.get();
                    }

                    const T* operator->() const
                    {
                        return value_.get();
                    }

                    const T* get() const
                    {
                        return value_.get();
                    }

                    bool has_value() const
                    {
                        return static_cast<bool>(value_);
                    }

                private:
                    std::unique_ptr<T> value_;
            };
        }
    }
}

#endif
