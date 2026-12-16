/*
 * 2026 Hvate
 * All rights reserved.
 *
 * stream_serializer_t / stream_deserializer_t — 基于 std 流的记录读写模板：字段以空格分隔、一条记录一行。
 */
#ifndef __PLOUTUS_UTILS_STREAM_SERIALIZER_T__
#define __PLOUTUS_UTILS_STREAM_SERIALIZER_T__

#include "os/fstream.h"
#include "ploutus/interface/serializer_i.h"

#include <string>
#include <sstream>

namespace ploutus
{
    namespace utils
    {
        template <typename ostream_t>
        class stream_serializer_t : public i::serializer_i
        {
            public:
                explicit stream_serializer_t(ostream_t& os)
                  : os_(os), newline_(true)
                {
                }

                virtual ~stream_serializer_t() { }

            private:
                virtual void do_emit(const double& v) final
                {
                    lazy_open();
                    handle_space_and_newline();
                    os_ << v;
                }

                virtual void do_emit(const int64_t& v) final
                {
                    lazy_open();
                    handle_space_and_newline();
                    os_ << v;
                }

                virtual void do_emit(const uint64_t& v) final
                {
                    lazy_open();
                    handle_space_and_newline();
                    os_ << v;
                }

                virtual void do_emit(const std::string& v) final
                {
                    lazy_open();
                    handle_space_and_newline();
                    os_ << v;
                }

                virtual void do_commit()
                {
                    lazy_open();
                    os_ << std::endl;
                    newline_ = true;
                }

                void handle_space_and_newline()
                {
                    if (newline_)
                    {
                        newline_ = false;
                        return;
                    }
                    os_ << ' ';
                }

                virtual void lazy_open()
                {
                }
            private:
                ostream_t& os_;
                bool newline_;
        };

        template <typename istream_t>
        class stream_deserializer_t : public i::deserializer_i
        {
            public:
                explicit stream_deserializer_t(istream_t& is)
                  : is_(is), end_(false)
                {
                }

                virtual bool is_end()
                {
                    return end_;
                }

                virtual ~stream_deserializer_t() { }

            private:
                static bool _is_eol(typename istream_t::int_type v)
                {
                    return v == '\n' || v == '\r';
                }

                static bool _is_jumpable(typename istream_t::int_type v)
                {
                    return _is_eol(v) || v == '\t' || v == ' ';
                }

                void _skips(void)
                {
                    typename istream_t::int_type v;
                    while (is_ && _is_jumpable(v = is_.get()));
                    if (is_) is_.unget();
                }

            private:
                virtual void do_refresh() override final
                {
                    std::string line;
                    std::getline(is_, line);
                    iss_.clear();
                    iss_.str(line);
                }

                virtual void do_absorb(double& v) final
                {
                    iss_ >> v;
                }

                virtual void do_absorb(uint64_t& v) final
                {
                    iss_ >> v;
                }

                virtual void do_absorb(int64_t& v) final
                {
                    iss_ >> v;
                }

                virtual void do_absorb(std::string& v) final
                {
                    iss_ >> v;
                }

                virtual void do_finish() final
                {
                    _skips();
                    end_ = is_.eof();
                }
            private:
                istream_t& is_;
                bool end_;
                std::istringstream iss_;
        };
    }
}
#endif
