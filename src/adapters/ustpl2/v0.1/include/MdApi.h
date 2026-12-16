#ifndef __MD_API_
#define __MD_API_

#include <string>
#include <vector>
#include <functional>
#include <future>

std::future<void> RegisterServer(const std::string&, int, const std::string&, std::function<void(void*)>);

//filter instr on api level
void AddSubscription(const std::vector<std::string>&);

void DelSubscription(const std::vector<std::string>&);

#endif
