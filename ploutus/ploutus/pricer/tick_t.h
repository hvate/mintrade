/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_PRICER_TICK_T__
#define __PLOUTUS_PRICER_TICK_T__

#include "../db/entry_i.h"
#include "../db/etype_i.h"

namespace ploutus
{
    namespace pricer
    {
        class tick_t : public db::entry_i
        {
        public:
            tick_t(
                const time::calendar_time_t & time
                = time::calendar_time_t(),
                const double & price = 0,
                const uint64_t & volume = 0,
                const double & bid_price = 0,
                const uint64_t & bid_volume = 0,
                const double & ask_price = 0,
                const uint64_t & ask_volume = 0);
            tick_t(const tick_t &) = default;
            tick_t & operator = (const tick_t &) = default;
            friend bool operator == (const tick_t & t1, const tick_t & t2);
        private:
            virtual void do_emit(i::serializer_i & s) const override;
            virtual void do_absorb(i::deserializer_i & d) override;
        private:
            double price_;
            uint64_t volume_;
            double bid_price_;
            uint64_t bid_volume_;
            double ask_price_;
            uint64_t ask_volume_;
        };

        class tick_type_t : public db::etype_i
        {
        public:
            virtual std::string tag() const override;
            virtual entry_ptr_t new_entry() const override;
        };

        class oitick_t: public db::entry_i
        {
        public:
            oitick_t(
                const time::calendar_time_t & time
                = time::calendar_time_t(),
                const double & price = 0,
                const uint64_t & volume = 0,
                const double & bid_price = 0,
                const uint64_t & bid_volume = 0,
                const double & ask_price = 0,
                const uint64_t & ask_volume = 0,
                const uint64_t & open_interest = 0);
            oitick_t(const oitick_t &) = default;
            oitick_t & operator = (const oitick_t &) = default;
            friend bool operator == (const oitick_t & t1, const oitick_t & t2);
        private:
            virtual void do_emit(i::serializer_i & s) const override;
            virtual void do_absorb(i::deserializer_i & d) override;
        private:
            double price_;
            uint64_t volume_;
            double bid_price_;
            uint64_t bid_volume_;
            double ask_price_;
            uint64_t ask_volume_;
            uint64_t open_interest_;
        };

        class oitick_type_t : public db::etype_i
        {
        public:
            virtual std::string tag() const override;
            virtual entry_ptr_t new_entry() const override;
        };
    }
}

#endif