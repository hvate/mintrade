/*
 * 2026 Hvate
 * All rights reserved.
 *
 * date_serializer_t — 本模块核心类型声明。
 */
#ifndef __PLOUTUS_UTILS_DATE_SERIALIZER_T__
#define __PLOUTUS_UTILS_DATE_SERIALIZER_T__

#include "line_serializer_t.h"
#include "ploutus/interface/serializer_i.h"

#include <memory>
#include <boost/filesystem.hpp>

namespace ploutus
{
    namespace utils
    {
        class date_serializer_t : public i::serializer_i
        {
            public:
                date_serializer_t(const boost::filesystem::path& dir, const std::string& tag = "tick");
                std::string get_date() const
                {
                    return cur_date_;
                }

            private:
                virtual void do_prepare() final;
                virtual void do_emit(const double&) final;
                virtual void do_emit(const int64_t&) final;
                virtual void do_emit(const uint64_t&) final;
                virtual void do_emit(const std::string&) final;
                virtual void do_commit();

            private:
                const boost::filesystem::path dir_;
                const std::string post_fix_;
                std::string cur_date_;
                bool next_str_is_date_;
                std::shared_ptr<line_serializer_t> writer_;
        };

        class date_deserializer_t : public i::deserializer_i
        {
            public:
                date_deserializer_t(const boost::filesystem::path& dir, const std::string& date, const std::string& tag = "tick");
                virtual bool is_end() final;

            private:
                virtual void do_refresh() final;
                virtual void do_absorb(double&) final;
                virtual void do_absorb(int64_t&) final;
                virtual void do_absorb(uint64_t&) final;
                virtual void do_absorb(std::string&) final;
                virtual void do_finish() final;

            private:
                line_deserializer_t reader_;
                const std::string date_;
                bool next_str_is_date_;
        };
    }
}

#endif
