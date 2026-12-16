/*
 * 2026 Hvate
 * All rights reserved.
 *
 * date_serializer_t 实现 — 按每条记录的日期字段切换输出文件，文件后缀按 tag 算（tick 没有 tag 后缀）。
 */

#include "date_serializer_t.h"

using boost::filesystem::path;
using namespace ploutus::utils;

static inline std::string _calc_postfix(const std::string& tag)
{
    return (tag == "tick") ? ".txt" : "." + tag + ".txt";
}

date_serializer_t::date_serializer_t(const path& dir, const std::string& tag)
  : dir_(dir),
    post_fix_(_calc_postfix(tag)),
    next_str_is_date_(false)
{
}

void date_serializer_t::do_prepare()
{
    next_str_is_date_ = true;
}

void date_serializer_t::do_emit(const double& v)
{
    writer_->emit(v);
}

void date_serializer_t::do_emit(const uint64_t& v)
{
    writer_->emit(v);
}

void date_serializer_t::do_emit(const int64_t& v)
{
    writer_->emit(v);
}

void date_serializer_t::do_emit(const std::string& v)
{
    if (next_str_is_date_)
    {
        if (cur_date_ != v)
        {
            cur_date_ = v;
            writer_.reset(new line_serializer_t(dir_ / (cur_date_ + post_fix_)));
        }

        writer_->prepare();
        next_str_is_date_ = false;
        return;
    }

    writer_->emit(v);
}

void date_serializer_t::do_commit()
{
    writer_->commit();
}

date_deserializer_t::date_deserializer_t(const path& dir, const std::string& date, const std::string& tag)
  : reader_(dir / (date + _calc_postfix(tag))),
    date_(date),
    next_str_is_date_(false)
{
}

void date_deserializer_t::do_refresh()
{
    next_str_is_date_ = true;
    reader_.refresh();
}

void date_deserializer_t::do_absorb(double& v)
{
    reader_.absorb(v);
}

void date_deserializer_t::do_absorb(uint64_t& v)
{
    reader_.absorb(v);
}

void date_deserializer_t::do_absorb(int64_t& v)
{
    reader_.absorb(v);
}

void date_deserializer_t::do_absorb(std::string& v)
{
    if (next_str_is_date_)
    {
        v = date_;
        next_str_is_date_ = false;
        return;
    }

    reader_.absorb(v);
}

void date_deserializer_t::do_finish()
{
    reader_.finish();
}

bool date_deserializer_t::is_end()
{
    return reader_.is_end();
}

