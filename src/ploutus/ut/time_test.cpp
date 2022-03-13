/*
 * Copyright 2017 YanYun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zyan Wu
 */

#include "../time/clock_time_t.h"
#include "../time/time_t.h"
#include "../time/calendar_time_t.h"
#include <boost/date_time/posix_time/posix_time.hpp>
#include <string>
#include <sstream>
#include <fstream>
#include <cassert>
#include <type_traits>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/date_time/c_local_time_adjustor.hpp>
#include <chrono>
#include <catch.hpp>
#include <vector>
#include <algorithm>
#include <iostream>

using namespace ploutus::time;
using boost::gregorian::date;
using boost::gregorian::from_undelimited_string;
using boost::posix_time::ptime;
using boost::posix_time::time_duration;
using boost::posix_time::duration_from_string;
using boost::date_time::c_local_adjustor;
using namespace std;

namespace
{
    class ref_time_t: public ploutus::time::time_t<boost::posix_time::ptime, ref_time_t>
    {
        private:
            typedef time_t<boost::posix_time::ptime, ref_time_t> base_t;
        public:
            typedef boost::gregorian::date::year_type year_t;
            typedef boost::gregorian::date::month_type month_t;
            typedef boost::gregorian::date::day_type day_t;
            typedef boost::gregorian::date date_t;
            typedef clock_time_t::hour_t hour_t;
            typedef clock_time_t::minute_t minute_t;
            typedef clock_time_t::second_t second_t;
            typedef clock_time_t::micro_t micro_t;
            typedef clock_time_t time_t;
        public:
            ref_time_t(
                    year_t year = 1400,
                    month_t month = 1,
                    day_t day = 1,
                    hour_t hour = 0,
                    minute_t min = 0,
                    second_t sec = 0,
                    micro_t micro = 0);
            ref_time_t(const std::string & date, const std::string & time);
            explicit ref_time_t(const std::string & str);
            explicit ref_time_t(const boost::posix_time::ptime & t) : base_t(t)
            {
            }
            static uint64_t sec2nano(uint64_t sec);
            static ref_time_t local_time();
            static ref_time_t utc_time();
            static ref_time_t from_nano_since_epoch(uint64_t nano);
            ref_time_t(const date_t & date, const time_t & time);
            operator std::string() const;
            std::string date_str() const;
            std::string time_str() const;
            date_t date() const;
            time_t time() const;
            uint64_t nano_since_epoch();
        private:
            static const boost::posix_time::ptime _epoch;
    };
    ref_time_t::ref_time_t(
            year_t year,
            month_t month,
            day_t day,
            hour_t hour,
            minute_t min,
            second_t sec,
            micro_t micro )
        : base_t(
                date_t(year, month, day),
                clock_time_t(hour, min, sec, micro))
    {
    }

    static const char DATE_TIME_DELIM = 'T';

    static inline ptime _str2ptime(
            const std::string & date, const std::string & time)
    {
        return ptime(
                from_undelimited_string(date),
                clock_time_t(time));
    }

    static inline ptime _str2ptime(const std::string & str)
    {
        size_t pos = str.find(DATE_TIME_DELIM);
        assert(pos != std::string::npos);
        return _str2ptime(str.substr(0, pos), str.substr(pos + 1));
    }

    ref_time_t::ref_time_t(
            const std::string & date, const std::string & time)
        : base_t(_str2ptime(date, time))
    {
    }

    ref_time_t::ref_time_t(const std::string & str)
        : base_t(_str2ptime(str))
    {
    }

    ref_time_t::ref_time_t(const date_t & date, const time_t & time)
        : base_t(ptime(date, time_duration(time)))
    {
    }


    ref_time_t::operator std::string() const
    {
        using boost::gregorian::to_iso_string;
        return date_str() + DATE_TIME_DELIM + time_str();
    }
    std::string ref_time_t::date_str() const
    {
        return to_iso_string(date());
    }
    std::string ref_time_t::time_str() const
    {
        return std::string(time());
    }

    ref_time_t::date_t ref_time_t::date() const
    {
        return ptime(*this).date();
    }

    ref_time_t::time_t ref_time_t::time() const
    {
        return time_t(ptime(*this).time_of_day());
    }

    static const uint64_t kNanoPerSec = 1000000000;

    ref_time_t ref_time_t::utc_time()
    {
        using namespace std::chrono;
        auto now = high_resolution_clock::now();
        auto d = duration_cast<nanoseconds>(now.time_since_epoch()).count();
        auto sec = d / kNanoPerSec;
        auto nsec = d % kNanoPerSec;
        static const auto zero_time = boost::posix_time::from_time_t(0);
        return ref_time_t(
                zero_time + 
                boost::posix_time::seconds(static_cast<long>(sec)) +
                boost::posix_time::nanoseconds(nsec));
    }
    ref_time_t ref_time_t::local_time()
    {
        return ref_time_t(
                c_local_adjustor<ptime>::utc_to_local(utc_time()));
    }

    uint64_t ref_time_t::sec2nano(uint64_t sec)
    {
        return sec * kNanoPerSec;
    }
    const ptime ref_time_t::_epoch = boost::posix_time::time_from_string("1970-01-01 00:00:00.000");

    uint64_t ref_time_t::nano_since_epoch()
    {
        const time_duration duration = ptime(*this) - _epoch; 
        static_assert(sizeof(long) == sizeof(uint64_t), "Require Linux 64 system");
        return static_cast<uint64_t>(duration.total_nanoseconds());
    }

    ref_time_t ref_time_t::from_nano_since_epoch(uint64_t nano)
    {
        return ref_time_t(_epoch + boost::posix_time::nanoseconds(nano));
    }
}

template<typename TIME>
void profile_time(uint64_t & max, double & avg)
{
    auto last = TIME::local_time().nano_since_epoch();
    vector<uint64_t> perf;
    perf.resize(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto cur = TIME::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *max_element(perf.begin(), perf.end());
    avg = accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

template<typename TIME>
void profile_from_nano(uint64_t & max, double & avg)
{
    vector<uint64_t> perf;
    perf.resize(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto last = calendar_time_t::local_time().nano_since_epoch();
        TIME::from_nano_since_epoch(111111111);
        auto cur = calendar_time_t::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *max_element(perf.begin(), perf.end());
    avg = accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

template<typename TIME>
void profile_string(uint64_t & max, double & avg)
{
    vector<uint64_t> perf;
    perf.resize(100000);
    for (size_t i = 0; i < perf.size(); ++i)
    {
        auto last = calendar_time_t::local_time().nano_since_epoch();
        string(TIME::local_time());
        auto cur = calendar_time_t::local_time().nano_since_epoch();
        perf[i] = cur - last;
        last = cur;
    }
    max = *max_element(perf.begin(), perf.end());
    avg = accumulate(perf.begin(), perf.end(), 0.0) / perf.size();
}

TEST_CASE("calendar_time_t test", "[calendar]")
{
    calendar_time_t time("20170302T23:40:00.456");
    calendar_time_t time2("20170302", "23:40:00.456");
    ref_time_t ref("20170302T23:40:00.456");
    SECTION("constructors section")
    {
        REQUIRE(time.nano_since_epoch() == ref.nano_since_epoch());
        REQUIRE(time2.nano_since_epoch() == ref.nano_since_epoch());
        REQUIRE(calendar_time_t::from_nano_since_epoch(ref.nano_since_epoch()).nano_since_epoch()
                == ref.nano_since_epoch());
    }
    SECTION("string function section")
    {
        REQUIRE(string(time) == string(ref));
        REQUIRE(time.date_str() == ref.date_str());
        REQUIRE(time.time_str() == ref.time_str());
    }
    SECTION("local_time section")
    {
        auto t1 = ref_time_t::local_time().nano_since_epoch();
        auto t2 = calendar_time_t::local_time().nano_since_epoch();
        auto t3 = ref_time_t::local_time().nano_since_epoch();
        REQUIRE(t1 <= t2);
        REQUIRE(t2 <= t3);
    }
}
TEST_CASE("calendar_time_t performance", "[hide][perf]")
{
        uint64_t max1, max2;
        double avg1, avg2;
        profile_time<ref_time_t>(max1, avg1);
        profile_time<calendar_time_t>(max2, avg2);
        cout << "max/avg ref::local_time is " << max1 << '/'<< avg1 << "ns" <<endl;
        cout << "max/avg local_time is " << max2 << '/' << avg2 << "ns" <<endl;
        profile_from_nano<ref_time_t>(max1, avg1);
        profile_from_nano<calendar_time_t>(max2, avg2);
        cout << "max/avg ref::from_nano is " << max1 << '/' << avg1 << "ns" <<endl;
        cout << "max/avg from_nano is " << max2 << '/' << avg2 << "ns" <<endl;
        profile_string<ref_time_t>(max1, avg1);
        profile_string<calendar_time_t>(max2, avg2);
        cout << "max/avg time to ref::string is " << max1 << '/' << avg1 << "ns" <<endl;
        cout << "max/avg time to string is " << max2 << '/' << avg2 << "ns" <<endl;
}
