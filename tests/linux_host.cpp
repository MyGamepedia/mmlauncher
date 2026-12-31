// Linux VSP negotiation fixture. Build once as a host and once as a plugin.
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

struct Callbacks
{
	virtual int Load() = 0;
	virtual int Unload() = 0;
};

#ifdef TEST_PLUGIN
struct Plugin : Callbacks
{
	int Load() override { return 42; }
	int Unload() override { return 43; }
};
extern "C" void *CreateInterface( const char *name, int *status )
{
	static Plugin plugin;
	bool match = !strcmp( name, "ISERVERPLUGINCALLBACKS001" );
	if ( status )
		*status = match ? 0 : 1;
	return match ? &plugin : nullptr;
}
#else
int main( int argc, char **argv )
{
	if ( argc != 4 )
		return 2;
	// Black Mesa already has a different server.so with a global factory.
	void *game = dlopen( argv[3], RTLD_NOW | RTLD_GLOBAL );
	if ( !game )
	{
		fprintf( stderr, "%s\n", dlerror() );
		return 11;
	}
	void *launcher = dlopen( argv[1], RTLD_NOW | RTLD_LOCAL );
	if ( !launcher )
	{
		fprintf( stderr, "%s\n", dlerror() );
		return 3;
	}
	using Factory = void *(*)( const char *, int * );
	auto factory = reinterpret_cast<Factory>( dlsym( launcher, "CreateInterface" ) );
	if ( !factory || factory( nullptr, nullptr ) || factory( "ServerGameDLL005", nullptr ) ||
		factory( "ISERVERPLUGINCALLBACKS001x", nullptr ) )
		return 4;
	int status = 0;
	if ( factory( "ISERVERPLUGINCALLBACKS003", &status ) || status != 1 )
		return 5;
	if ( !strcmp( argv[2], "metamod" ) )
	{
		void *object = factory( "ISERVERPLUGINCALLBACKS002", &status );
		if ( !object || status != 0 )
			return 9;
		dlclose( launcher );
		Dl_info owner{};
		if ( !dladdr( object, &owner ) || !strstr( owner.dli_fname, "/addons/metamod/bin/server.so" ) )
			return 10;
		printf( "VSP002 owner: %s\n", owner.dli_fname );
		return 0;
	}
	if ( factory( "ISERVERPLUGINCALLBACKS002", nullptr ) )
		return 5;
	auto vsp = static_cast<Callbacks *>( factory( "ISERVERPLUGINCALLBACKS001", &status ) );
	if ( !strcmp( argv[2], "local" ) )
		return !vsp && status == 1 ? 0 : 6;
	if ( !vsp || status || vsp != factory( "ISERVERPLUGINCALLBACKS001", nullptr ) )
		return 7;
	auto gameFactory = reinterpret_cast<Factory>( dlsym( game, "CreateInterface" ) );
	if ( !gameFactory || vsp == gameFactory( "ISERVERPLUGINCALLBACKS001", nullptr ) )
		return 12;
	dlclose( launcher );
	return vsp->Load() == 42 && vsp->Unload() == 43 ? 0 : 8;
}
#endif
