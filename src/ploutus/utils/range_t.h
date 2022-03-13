/* 2014 Zhenyu Wu
 * All rights reserved.
 */
#ifndef __PLOUTUS_UTILS_RANGE_T__
#define __PLOUTUS_UTILS_RANGE_T__

#include <vector>

namespace ploutus
{
    namespace utils
    {
        template <typename T>
        class range_t
        {
        public:
            enum relation_t : uint8_t
            {
                AHEAD,
                INTER_AHEAD,
                CONTAINING,
                SAME,
                CONTAINED,
                INTER_AFTER,
                AFTER
            };

        public:
            template <typename I>
            range_t(const I & beg, const I & end) : beg_(beg), end_(end)
            {
                assert(beg_ < end_);
            }

            range_t(const range_t &) = default;
            range_t & operator = (const range_t &) = default;

            virtual ~range_t()
            {
            }

            T beg() const
            {
                return beg_;
            }

            T end() const
            {
                return end_;
            }

            relation_t relate(const range_t & r) const
            {
                if (beg_ < r.beg_)
                {
                    if (end_ <= r.beg_)
                    {
                        return AHEAD;
                    }
                    else if (end_ < r.end_)
                    {
                        return INTER_AHEAD;
                    }
                    else
                    {
                        return CONTAINING;
                    }
                }
                else if (beg_ > r.beg_)
                {
                    if (end_ <= r.end_)
                    {
                        return CONTAINED;
                    }
                    else if (beg_ < r.end_)
                    {
                        return INTER_AFTER;
                    }
                    else
                    {
                        return AFTER;
                    }
                }
                else
                {
                    if (end_ < r.end_)
                    {
                        return CONTAINED;
                    }
                    if (end_ > r.end_)
                    {
                        return CONTAINING;
                    }
                    else
                    {
                        return SAME;
                    }
                }
            }

            bool does_intersect(const range_t & r) const
            {
                switch (relate(r))
                {
                case AHEAD:
                case AFTER:
                    return false;
                default:
                    return true;
                }
            }

            template <typename R>
            static R intersect(const R & r1, const R & r2)
            {
                switch (r1.relate(r2))
                {
                case INTER_AHEAD:
                    return R(r2.beg_, r1.end_);
                case INTER_AFTER:
                    return R(r1.beg_, r2.end_);
                case CONTAINING:
                    return r2;
                default:
                    assert(false);
                case CONTAINED:
                case SAME:
                    return r1;
                }
            }

            friend bool operator == (const range_t & r1, const range_t & r2)
            {
                return r1.relate(r2) == range_t::SAME;
            }

        private:
            T beg_;
            T end_;
        };

        template <typename R>
        class sequenced_ranges_t : private std::vector<R>
        {
        private:
            typedef std::vector<R> base_t;

        public:
            template <typename ...arg_Ts>
            sequenced_ranges_t(arg_Ts... paras) : base_t(paras...)
            {
                R * last = nullptr;
                for (auto & range : *this)
                {
                    if (last)
                    {
                        assert(last->relate(range) == R::AHEAD);
                        last = &range;
                    }
                }
            }

            using base_t::begin;
            using base_t::end;
            using base_t::rbegin;
            using base_t::rend;
            using base_t::empty;
            using base_t::iterator;
            using base_t::const_iterator;
            using base_t::operator [];
            using base_t::size;
            using base_t::insert;

            void push_back(const R & r)
            {
                if (!empty())
                {
                    assert(r.relate(this->at(size() - 1)) == R::AFTER);
                }
                base_t::push_back(r);
            }

            sequenced_ranges_t intersect(const R & r) const
            {
                sequenced_ranges_t ranges;
                for (auto & sub : *this)
                {
                    auto relation = r.relate(sub);
                    if (relation == R::AHEAD)
                    {
                        break;
                    }
                    else if (relation == R::AFTER)
                    {
                        continue;
                    }
                    ranges.push_back(r.intersect(sub));
                }
                return ranges;
            }

            friend bool operator == (const sequenced_ranges_t & rs1, const sequenced_ranges_t & rs2)
            {
                return static_cast<const base_t &>(rs1) == static_cast<const base_t &>(rs2);
            }
        };
    }
}

#endif
