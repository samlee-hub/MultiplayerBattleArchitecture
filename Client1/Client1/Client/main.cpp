#include <iostream>
#include "Client.h"

using namespace std;

int main()
{
    Client client;

    if (!client.Connect("127.0.0.1", 5555))
    {
        cout << "Client startup failed" << endl;
        return 1;
    }

    client.Run();
    return 0;
}
