#include "server/server.hpp"
#include "store/store.hpp"

int main()
{
    // 1. Load config
    store* s = new_store();
    
    // 2. Initialize shard manager
	
    
    // 3. Initialize AOF

	
    // 4. Start TCP server
    tcp_server(s);

    return 0;
}
