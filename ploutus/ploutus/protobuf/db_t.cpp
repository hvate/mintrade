/*
* Copyrights (c) 2014 Zhenyu Wu
* All rights reserved.
*/
#include "db_t.h"
#include <boost/filesystem.hpp>

using namespace ploutus::protobuf;

db_t::db_t(const boost::filesystem::path & root)
    : root_(root)
{
    boost::filesystem::create_directories(root);
}

std::shared_ptr<storage_t> db_t::get_storage(const std::string & date)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto storage = stos_[date].lock();
    if (!storage)
    {
        stos_[date] = storage = std::shared_ptr<storage_t>(new storage_t(root_/date));
    }
    return storage;
}
