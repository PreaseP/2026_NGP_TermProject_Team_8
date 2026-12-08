#include "ServerApp.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

int main()
{
	auto app = std::make_unique<ServerApp>();
	if (!app->Init(SERVER_PORT)) {
		std::fprintf(stderr, "Server initialization failed (TCP port %u).\n",
			static_cast<unsigned int>(SERVER_PORT));
		return EXIT_FAILURE;
	}

	const int result = app->Run();
	app->Shutdown();
	if (result != EXIT_SUCCESS) {
		std::fputs("Server run failed.\n", stderr);
	}
	return result;
}
