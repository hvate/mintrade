/*
 * 2026 Hvate
 * All rights reserved.
 *
 * td_exchange_t — ctp 交易 adapter，报单/撤单/查询转发至柜台。
 */
#ifndef __CTP_TD_EXCHANGE_T__
#define __CTP_TD_EXCHANGE_T__

#include "ploutus/log/logger_t.h"
#include "ploutus/protobuf/msg_t.h"
#include "ploutus/interface/sender_i.h"
#include "ploutus/interface/lifecycle_i.h"
#include "ploutus/interface/order_recovery_i.h"
#include "ploutus/interface/order_ref_source_i.h"
#include "ploutus/interface/td_session_source_i.h"
#include "ploutus/interface/external_order_source_i.h"

#include <memory>
#include <string>

class CThostFtdcTraderApi;

namespace ctp
{
    /**
     * CTP 交易流文件目录（私有流断点续传的位置等，Private.con 一类文件）：flow_dir 为空时取
     * "ctp_flow/td_<经纪商>_<账户>/"（相对当前目录），每个账户一个；结尾补 "/"（CTP 直接拿它拼文件名）。
     * 经纪商、账户里除字母、数字、'-'、'_'、'.' 以外的字符换成 '_'。
     * @param broker 经纪商代码
     * @param user 账户
     * @param flow_dir 指定的目录，空 = 按账户取默认
     * @return 以 "/" 结尾的目录
     */
    std::string td_flow_path(const std::string& broker, const std::string& user, const std::string& flow_dir);

    /**
     * 取 td_flow_path 的目录并建好（已有就直接用）。
     * @param broker 经纪商代码
     * @param user 账户
     * @param flow_dir 指定的目录，空 = 按账户取默认
     * @return 以 "/" 结尾的目录
     * @throws std::runtime_error 目录建不了（比如同名的是个文件）
     */
    std::string make_td_flow_dir(const std::string& broker, const std::string& user, const std::string& flow_dir);

    class td_exchange_t final : public ploutus::i::sender_i, public ploutus::i::lifecycle_i, public ploutus::i::order_recovery_i,
        public ploutus::i::external_order_source_i, public ploutus::i::td_session_source_i, public ploutus::i::order_ref_source_i
    {
        public:
            /** 流文件放在按账户分的默认目录（见 td_flow_path），同一进程里开几个账户互不覆盖 */
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password);
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid, const std::string& authcode);
            /**
             * 指定流文件目录。
             * @param appid 看穿式认证的 AppID，空 = 不认证
             * @param authcode 看穿式认证的认证码
             * @param flow_dir 流文件目录，空 = 按账户取默认；不存在就建，建不了抛 std::runtime_error
             */
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, const std::string& appid,
                const std::string& authcode, const std::string& flow_dir);
            /** 用给定的柜台 API 实例（单测里的假实现）代替新建的 CTP API；本对象接管它，shutdown 时 Release */
            td_exchange_t(const std::string& ip, const std::string& broker, const std::string& user, const std::string& password, CThostFtdcTraderApi* api);

            td_exchange_t(const td_exchange_t&) = delete;
            td_exchange_t& operator = (const td_exchange_t&) = delete;
            ~td_exchange_t();
            virtual void send(ploutus::protobuf::msg_t& req, std::shared_ptr<ploutus::i::receptor_i> receptor) override final;
            /** 断开柜台 API 并停掉本适配器的线程（FTDC 模板 shutdown）；幂等，不得在柜台回调线程上调用 */
            void shutdown() override;

            void reconcile_order(uint64_t td_id, const std::string& session, const std::string& contract,
                const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;

            void set_external_order_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;
            /** 连上前置、登录成功 / 失败、断线时推 TD_SESSION */
            void set_session_receptor(const std::shared_ptr<ploutus::i::receptor_i>& receptor) override;
            /** 预取下一个 OrderRef 和当前登录会话；还没登录成功过返回 false */
            bool reserve_order_ref(uint64_t& td_id, std::string& session) override;

        private:
            class exchange_imp_t;
            std::unique_ptr<exchange_imp_t> impl_;
    };
}

#endif
