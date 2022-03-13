/*
 * Copyright 2017 Yan Yun Tech Co., Ltd.
 * All rights reserved.
 *
 * @author Zhenyu Wu
 */
#ifndef __PLOUTUS_PROTOBUF_UTILS__
#define __PLOUTUS_PROTOBUF_UTILS__

#include "src/ploutus/protobuf/order_t.pb.h"
#include "src/ploutus/protobuf/market_data_t.pb.h"

namespace ploutus
{
    namespace protobuf
    {
        static inline bool is_valid(const market_data_t& md)
        {
            return (md.bid(0).price() > 0 && md.ask(0).price() > 0 && md.bid(0).volume() > 0 && md.ask(0).volume() > 0);
        }

        static inline double get_mid_px(const market_data_t& md)
        {
            if (is_valid(md))
            {
                return (md.bid(0).price() + md.ask(0).price())/2;
            }
            else if (md.bid(0).price() > 0 && md.bid(0).volume() > 0)
            {
                return md.bid(0).price();
            }
            else if (md.ask(0).price() > 0 && md.ask(0).volume() > 0)
            {
                return md.ask(0).price();
            }
            else
            {
                // should be an error
                return 0.0;
            }
        }
    }
}


#endif
