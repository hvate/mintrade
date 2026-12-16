// @Author:   citicsf
// @Date:     2019/11/30
// @Brief:

#ifndef __REMD_REMDAPI_H__
#define __REMD_REMDAPI_H__

#include "REMDApiStruct.h"

#if defined(_MSC_VER) || defined(WIN32) || defined(WIN64) || defined(_WINDOWS)
#ifdef REMD_API_EXPORT
#define REMD_API __declspec(dllexport)
#else
#define REMD_API __declspec(dllimport)
#endif
#else
#define CTCSF_REMD_API __attribute((visibility("default")))
#endif


#ifdef __cplusplus
extern "C" {
#endif

enum REMD_ERROR {
    REMD_ERR_UNKOWN = -200,                // 未知错误

    REMD_ERR_INITIALIZE_FAILURE = -100,  // 初始化socket环境失败
    REMD_ERR_NETWORK_ERROR,              // 网络连接出现问题
    REMD_ERR_INVALID_PARAMS,             // 输入参数无效
    REMD_ERR_VERIFY_FAILURE,             // 登陆验证失败：原因为用户名或者密码错误；超出登陆数量
    REMD_ERR_NO_AUTHORIZED_MARKET,       // 所有请求的市场都没有授权
    REMD_ERR_NO_CODE_TABLE,              // 所有请求的市场该天都没有代码表
    REMD_ERR_IN_REBUILDING,              // 数据重建未完成：当前有正在重传的请求时，再次请求重建数据

    REMD_ERR_SUCCESS = 0,                // 成功
};

// 创建句柄，同步函数，如果成功，则返回句柄，否则返回NULL
// REMD_ERROR参数可为NULL
CTCSF_REMD_API REMDHandle REMD_Open(const REMD_OpenSetting*, REMD_ERROR*);

// 创建句柄，同步函数，如果成功，则返回句柄，否则返回NULL
// REMD_ERROR参数可为NULL
// 连接的是原始数据服务
CTCSF_REMD_API REMDHandle REMD_OpenRaw(const REMD_RawOpenSetting*, REMD_ERROR*);

// 关闭句柄
CTCSF_REMD_API void REMD_Close(REMDHandle);

// 获取指定市场的代码表，SH,SZ
// 获取到的代码表，需要调用REMD_Free来释放内存
CTCSF_REMD_API REMD_ERROR REMD_GetCodeTable(REMDHandle, const char* szMarket,
                                          REMD_CODEINFO** pCodeList,
                                          uint32_t* nCount);

// 获取指定代码（格式为REMD_Code）的详细期权信息
// pOption指针内容将被修改为对应的期权信息
CTCSF_REMD_API REMD_ERROR REMD_GetOptionCodeInfo(REMDHandle,
                                               const char* szRemdCode,
                                               REMD_OPTION_CODEINFO* pOption);

// 更新订阅信息
// szCodeList为待{设置、增加、删除}的证券列表
// 若订阅更新为REMD_ALL，则忽略szCodeList
CTCSF_REMD_API REMD_ERROR REMD_UpdateSubscription(REMDHandle,
                                                REMD_SUBSCRIPTION_UPDATE,
                                                const char* szRemdCodeList);

// 线程阻塞，该函数返回后则句柄被释放，不可以在回调函数中调用
CTCSF_REMD_API void REMD_Wait(REMDHandle);

// 释放内存
CTCSF_REMD_API void REMD_Free(void*);

// 版本号
CTCSF_REMD_API const char* REMD_Version();


//////////////////////////////////////////////////////////////////////////
// 以下为主动获取行情接口
// API会主动向服务器请求最新的行情信息，函数将被阻塞，直到数据或错误返回
// 因此不可以在任何回调函数内使用，应当在其他线程中调用

//获取当前最新行情,szMarket（SH,SZ）,需调用REMD_Free(void*)释放内存
CTCSF_REMD_API REMD_ERROR REMD_GetLastMarketData(REMDHandle handle,
                                               const char* szMarket,
                                               REMD_SecuritySnapShot** pMarketData,
                                               int* nCount);

//获取当前最新指数,szMarket(SH,SZ),需调用REMD_Free(void*)释放内存
CTCSF_REMD_API REMD_ERROR REMD_GetLastIndexData(REMDHandle handle,
                                              const char* szMarket,
                                              REMD_IndexSnapShot** pIndexData,
                                              int* nCount);

//获取当前最新期货/期权,szMarket(SH,SZ),需调用REMD_Free(void*)释放内存
CTCSF_REMD_API REMD_ERROR REMD_GetLastFutureData(REMDHandle handle,
                                               const char* szMarket,
                                               REMD_FutureSnapShot** pFutureData,
                                               int* nCount);


////////////////////////////////////////////////////////////////////////////////
// 以下是行情重建接口

// 请求重建结构化数据，序列号范围[start, end)
// 收到的数据会在pfDataHandler中得到
CTCSF_REMD_API REMD_ERROR REMD_RebuildStructData(REMDHandle,
                                               SeqType start, SeqType end,
                                               REMD_DataHandler pfDataHandler);

// 请求重建交易所数据，序列号范围[start, end)
// 收到的数据会在pfDataHandler中得到
CTCSF_REMD_API REMD_ERROR REMD_RebuildRawData(REMDHandle, REMD_Market,
                                            SeqType start, SeqType end,
                                            REMD_DataHandler pfDataHandler);

#ifdef __cplusplus
}
#endif  // __cplusplus


#endif // __REMD_REMDAPI_H__