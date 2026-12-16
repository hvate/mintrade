/*
 * 2026 Hvate
 * All rights reserved.
 *
 * bar_t / oibar_t — K 线记录（开高低收、成交量；oibar_t 另带持仓量），存进 db 的流水；bar_type_t / oibar_type_t 是对应的记录类型。
 */
#ifndef __PLOUTUS_PRICER_BAR_T__
#define __PLOUTUS_PRICER_BAR_T__

#include "db/entry_i.h"
#include "db/etype_i.h"
#include "ploutus/time/duration_t.h"

namespace ploutus
{
    namespace pricer
    {
        class bar_t : public db::entry_i
        {
            public:
                bar_t(const time::calendar_time_t& time = time::calendar_time_t(), const double& price = 0, const uint64_t& new_volume = 0);
                bar_t(const bar_t&) = default;
                bar_t& operator = (const bar_t&) = default;
                void update(const double& price, const uint64_t& new_volume);

                double get_open() const
                {
                    return open_;
                }

                double get_close() const
                {
                    return close_;
                }

                double get_high() const
                {
                    return high_;
                }

                double get_low() const
                {
                    return low_;
                }

                uint64_t get_volume() const
                {
                    return volume_;
                }

            private:
                virtual void do_emit(i::serializer_i& s) const override;
                virtual void do_absorb(i::deserializer_i& d) override;

            private:
                double   open_; 
                double   high_;
                double   low_;
                double   close_;
                uint64_t volume_;
        };

        class oibar_t : public db::entry_i
        {
            public:
                oibar_t(const time::calendar_time_t& time = time::calendar_time_t(), const double& open = 0, const double& high = 0, const double& low = 0, const double& close = 0, const uint64_t& volume = 0, const uint64_t& oi = 0);
                oibar_t(const oibar_t&) = default;
                oibar_t& operator = (const oibar_t&) = default;

            private:
                virtual void do_emit(i::serializer_i& s) const override;
                virtual void do_absorb(i::deserializer_i& d) override;

            private:
                double   open_;
                double   high_; 
                double   low_;
                double   close_;
                uint64_t volume_;
                uint64_t open_interest_;
        };

        class bar_type_t : public db::etype_i
        {
            public:
                explicit bar_type_t(const time::minutes_t& inter);
                virtual std::string tag() const override;
                virtual entry_ptr_t new_entry() const override;

            private:
                std::string tag_;
        };

        class oibar_type_t : public db::etype_i
        {
            public:
                explicit oibar_type_t(const std::string& tag);
                virtual std::string tag() const override;
                virtual entry_ptr_t new_entry() const override;

            private:
                std::string tag_;
        };
    }
}

#endif
