/*
 * 2026 Hvate
 * All rights reserved.
 *
 * rem_trade_demo — 直接调用 REM EesTraderApi 的独立样例（连接、登录、回调），不经 ploutus，未纳入主工程 CMake（编译方法见同目录 README.md）。
 */

#include<iostream>
#include <cstring>
#include <string>
#include "EesTraderApi.h"
#include <condition_variable>
#include <mutex>
#include <atomic>
#include <stdlib.h>
#include <functional>
using namespace std;
class S : public EESTraderEvent
{
    public:

        virtual void OnFrontConnected() = 0;
        virtual void OnRspUserLogin() = 0;
        virtual void OnOrderAccept(EES_OrderAcceptField* pAccept)
        {
            cout << "OnOrderAccept  back" << endl;
        }

        virtual void OnOrderReject(EES_OrderRejectField* pReject)
        {
            cout << "OnOrderReject  back" << endl;
        }

        virtual void OnOrderMarketAccept(EES_OrderMarketAcceptField* pAccept)
        {
            cout << "OnOrderMarketAccept  back" << endl;
        }

        virtual void OnOrderMarketReject(EES_OrderMarketRejectField* pReject)
        {
            cout << "OnOrderMarketReject  back" << endl;
        }

        virtual void OnOrderExecution(EES_OrderExecutionField* pExec)
        {
            cout << "OnOrderMarketExecution  back" << endl;
        }

        virtual void OnOrderCxled(EES_OrderCxled* pCxled)
        {
            cout << "EES_OrderCxled  back" << endl;
        }

        virtual void OnCxlOrderReject(EES_CxlOrderRej* pReject )
        {
            cout << "OnCxlOrderReject  back" << endl;
        }

        virtual void OnConnection(ERR_NO errNo, const char* pErrStr )
        {
            cout << "OnConnection  back" << endl;
            OnFrontConnected();
        }

        virtual void OnUserLogon(EES_LogonResponse* pLogon)
        {
            cout << "OnUserLogon  back" << endl;
            OnRspUserLogin();
        }

};
class A
{
    public:
        A():api(CreateEESTraderApi())
        {
            char t1[64] = "0002275";
            char t2[64] = "7";
            strcpy(passWd, t1);
            strcpy(user, t2);
            sIp = "183.129.220.106";
            sPort = 40000;
            qIp = "183.129.220.106";
            qPort = 50000;
            location = "shfe";
        }

        void Register(S* s)
        {
            this->s = s;
        }

        void Init()
        {
            using namespace std;
            cout << "1111111111111111111" << endl;
            cout << s << endl;
            cout << sIp << endl;
            cout << sPort << endl;
            cout << qIp << endl;
            cout << qPort << endl;
            api->ConnServer(sIp.c_str(), sPort, s, qIp.c_str(), qPort);
            cout << "222222222222222222222222222222" << endl;
        }

        void ReqLogin()
        {
            api->UserLogon(user, passWd, "YanYun", "00-00-00-00-01");
        }
    private:
        char user[64];
        char passWd[64];
        string sIp;
        int sPort;
        string qIp;
        int qPort;
        string location;
        EESTraderApi* api;
        S* s;
};

class O : public S
{
    public:

         typedef std::function<A*()> func;
         virtual void OnFrontConnected() override final
         {
            a->ReqLogin();
         }

         virtual void OnRspUserLogin() override
        {
            unique_lock<mutex> lock(mutex_);
            cmd_success_ = true;
            cmd_cv_.notify_one();
        }

        O(A* a_):a(a_),cmd_success_(false)
        {

        }

        void run()
        {
            a->Register(this);
            a->Init();
            unique_lock<mutex> lock(mutex_);
            if(!cmd_success_) cmd_cv_.wait(lock);
        }

        O(func s):O(s())
        {
        }
    private:
        A* a;
        condition_variable cmd_cv_;
        std::atomic<bool> cmd_success_;
        mutex mutex_;
};
class T
{
    public:
        T();
    private:
        class exchange_imp_t;
        std::unique_ptr<exchange_imp_t> impl_;
};
class T::exchange_imp_t : private O
{
    public:
        using O::run;
        exchange_imp_t():O([](){
                     return new A();
                     })
                     {

                     }
};
T::T():impl_(new T::exchange_imp_t())
{
    impl_->run();
}

extern "C" void* test()
{
    T* a = new T();
    return a;

}
