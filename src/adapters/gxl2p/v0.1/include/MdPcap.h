#ifndef __MD_PCAP_
#define __MD_PCAP_

#include <string>
#include <functional>
#include <future>

std::future<void> RegisterServer(const std::string&, std::function<void(void*)>);

#endif
