#include "candidate_service.h"
int wmain(int argc,wchar_t** argv) {
 if(argc!=3 || std::wstring(argv[1])!=L"--worker") return 1;
 return aip1::worker_main(argv[2]);
}
