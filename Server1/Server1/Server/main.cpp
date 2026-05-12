#include <iostream>
#include "Server.h"

using namespace std;

int main()
{
    Server server;

    if (!server.Start(5555))
    {
        cout << "Server startup failed" << endl;
        return 1;
    }

    server.Run();
    return 0;
}
