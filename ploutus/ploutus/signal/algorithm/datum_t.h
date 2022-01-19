/* 2016 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_SIGNAL_DATUM_T__
#define __PLOUTUS_SIGNAL_DATUM_T__

#include "../../time/calendar_time_t.h"
#include "../../log/logger_t.h"

#include <functional>
#include <cmath>
#include <deque>

using ploutus::log::logger_t;

namespace ploutus
{
    namespace signal
    {
        namespace algorithm
        {
            struct default_data_t
            {
                uint64_t time;
                double val;
            };
            template <typename T=default_data_t>
            class datum_t
            {
                public:
                    typedef T data_t;
                    typedef std::function<double(const data_t&)> val_func_t;
                    static double default_valfunc(const data_t & d)
                    {
                        return d.val;
                    }

                    static double zero_valfunc(const data_t &)
                    {
                        return 0.0;
                    }
                public:
                    datum_t(
                            uint64_t secs,
                            size_t keep_extra = 0,
                            val_func_t val_func = default_valfunc):
                        nanos_(time::calendar_time_t::sec2nano(secs)),
                        ready_(nanos_==0),
                        sum_(0.0),
                        keep_extra_(keep_extra),
                        val_func_(val_func)
                    {
                    }

                    bool empty() const
                    {
                        return datum_.empty();
                    }
                    const data_t & back() const
                    {
                        return datum_.back();
                    }

                    const data_t & front() const
                    {
                        return datum_.front();
                    }

                    void add(const data_t & d)
                    {
                        datum_.push_back(d);
                        sum_ += val_func_(back());
                        check_ready();
                        clean_oldest();
                    }

                    bool is_ready() const
                    {
                        return ready_;
                    }

                    double get_sum() const
                    {
                        return sum_;
                    }

                    size_t get_size() const
                    {
                        return datum_.size();
                    }

                    double get_mean() const
                    {
                        return get_sum() / get_size();
                    }

                    double get_sample_variance() const
                    {
                        if (get_size()==1)
                        {
                            return 0.0;
                        }
                        auto mean = get_mean();
                        double sum = 0.0;
                        for (auto & d: datum_)
                        {
                            auto diff = val_func_(d) - mean;
                            sum += diff * diff;
                        }
                        return (sum / (get_size() - 1));
                    }

                    double get_sample_standard_deviation() const
                    {
                        return std::sqrt(get_sample_variance());
                    }
                private:
                    void clean_oldest()
                    {
                        if (datum_.empty() || !is_ready())
                        {
                            return;
                        }
                        if (nanos_ == 0)
                        {
                            while (get_size() > 1)
                            {
                                sum_ -= val_func_(front());
                                datum_.pop_front();
                            }
                            return;
                        }
                        const auto expected_nanos = nanos_ + (keep_extra_ == 0 ? 1 : 0);
                        while ((get_size() > keep_extra_ + 1)
                                && ((back().time - datum_[keep_extra_].time) >= expected_nanos))
                        {
                            sum_ -= val_func_(front());
                            datum_.pop_front();
                        }
                    }

                    void check_ready()
                    {
                        if (is_ready())
                        {
                            return;
                        }
                        if ((back().time - front().time) >= nanos_)
                        {
                            ready_ = true;
                        }
                    }
                private:
                    uint64_t nanos_;
                    std::deque<data_t> datum_;
                    bool ready_;
                    double sum_;
                    const size_t keep_extra_;
                    const val_func_t val_func_;
            };
        }
    }
}

#endif
