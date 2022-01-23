/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "csv_t.h"
#include <boost/tokenizer.hpp>
#include <fstream>
#include <sstream>
#include <cassert>

using boost::filesystem::path;
using namespace ploutus::utils;

csv_t::row_t::row_t(const std::string line) 
    : valid_(true)
{
    boost::char_separator<char> sep(",", nullptr, boost::keep_empty_tokens);
    boost::tokenizer<boost::char_separator<char>> tokens(line, sep);
    for (const auto & tok : tokens)
    {
        columns_.push_back(tok);
    }
}

csv_t::row_t::row_t() 
    : valid_(false)
{
}

size_t csv_t::row_t::col_num() const
{
    return columns_.size();
}

double csv_t::row_t::as_double(size_t col) const
{
    assert(col < col_num());
    return std::stod(columns_[col]);
}

uint64_t csv_t::row_t::as_uint(size_t col) const
{
    assert(col < col_num());
    return std::stoull(columns_[col]);
}

std::string csv_t::row_t::as_string(size_t col) const
{
    assert(col < col_num());
    auto raw = columns_[col];
    const auto WHITES = " \t";
    auto beg = raw.find_first_not_of(WHITES);
    if (beg == std::string::npos)
    {
        return std::string();
    }
    auto end = raw.find_last_not_of(WHITES);
    return raw.substr(beg, end - beg + 1);
}

csv_t::row_t::operator bool() const
{
    return valid_;
}

csv_t::csv_t(const path & dir) 
    : ifs_(new std::ifstream(dir.c_str()))
{
    assert(ifs_ && *ifs_);
}

csv_t::csv_t(const std::string & str) : ifs_(new std::istringstream(str))
{
    assert(ifs_);
}

csv_t::row_t csv_t::next_row()
{
    std::string line;
    if (std::getline(*ifs_, line))
    {
        return row_t(line);
    }
    return row_t();
}
