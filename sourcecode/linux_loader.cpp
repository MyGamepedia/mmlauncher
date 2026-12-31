// SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-SourceEngine-Exception
// See EXCEPTION for the additional permission.
#include "linux_loader.h"
#include "vdfparser.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <memory>
#include <stdexcept>
#include <sys/stat.h>

namespace
{
using std::string;
using std::runtime_error;
constexpr char Missing[] = "Missing Xenbase from the Workshop catalog. Check the subscription and Steam library.";

//-----------------------------------------------------------------------------
// Purpose: Report progress in the game console without loading another tier0.
//-----------------------------------------------------------------------------
void PrintLauncherStatus( const char *pszStage, const char *pszPath )
{
	// The engine can keep tier0 local. Borrow only a module it already owns.
	for ( const char *pszLibrary : { "libtier0.so", "libtier0_srv.so" } )
	{
		void *pTier = dlopen( pszLibrary, RTLD_NOW | RTLD_NOLOAD );
		if ( !pTier )
			continue;

		using MessageFn = void (*)( const char *, ... );
		MessageFn pfnMessage = reinterpret_cast<MessageFn>( dlsym( pTier, "Msg" ) );
		if ( pfnMessage )
			pfnMessage( "[mmlauncher] %s %s\n", pszStage, pszPath );
		dlclose( pTier );
		if ( pfnMessage )
			return;
	}

	fprintf( stderr, "[mmlauncher] %s %s\n", pszStage, pszPath );
}

[[noreturn]] void FileError( const string &path )
{
	const int code = errno;
	throw runtime_error( path + ": " + strerror( code ) );
}

mode_t Mode( const string &path )
{
	struct stat st;
	if ( lstat( path.c_str(), &st ) == 0 )
		return st.st_mode;
	if ( errno == ENOENT || errno == ENOTDIR )
		return 0;
	FileError( path );
}

string Parent( const string &path )
{
	const auto slash = path.rfind( '/' );
	if ( slash == string::npos )
		throw runtime_error( "Cannot determine the mod directory from the launcher path." );
	return path.substr( 0, slash );
}

string Name( const string &path )
{
	return path.substr( path.rfind( '/' ) + 1 );
}

bool IsItem( const string &name )
{
	return !name.empty() && name.find_first_not_of( "0123456789" ) == string::npos;
}

string ModDirectory()
{
	// Use a private address. Other Source modules also export CreateInterface.
	Dl_info info{};
	if ( !dladdr( &Missing[0], &info ) || !info.dli_fname )
		throw runtime_error( "Cannot locate mmlauncher.so." );
	std::unique_ptr<char, decltype(&free)> absolute( realpath( info.dli_fname, nullptr ), free );
	if ( !absolute )
		FileError( info.dli_fname );
	const string addons = Parent( absolute.get() );
	if ( Name( addons ) != "addons" )
		throw runtime_error( "Install mmlauncher.so in the mod's addons directory." );
	return Parent( addons );
}

string FindXenbase( const string &mod )
{
	const string parent = Parent( mod );
	string catalog = Parent( parent );
	if ( Name( catalog ) == "common" )
		catalog = Parent( catalog ) + "/workshop/content/362890";
	else if ( Name( catalog ) != "362890" || !IsItem( Name( parent ) ) )
		throw runtime_error( "Cannot locate the Black Mesa Workshop catalog from " + mod );

	std::unique_ptr<DIR, decltype(&closedir)> dir( opendir( catalog.c_str() ), closedir );
	if ( !dir )
	{
		if ( errno == ENOENT )
			throw runtime_error( Missing );
		FileError( catalog );
	}
	string incomplete;
	for ( ;; )
	{
		errno = 0;
		const dirent *entry = readdir( dir.get() );
		if ( !entry )
		{
			if ( errno )
				FileError( catalog );
			break;
		}
		if ( !IsItem( entry->d_name ) )
			continue;
		const string item = catalog + "/" + entry->d_name;
		const string root = item + "/xenbase";
		if ( !S_ISDIR( Mode( item ) ) || !S_ISDIR( Mode( root ) ) )
			continue;
		if ( S_ISDIR( Mode( root + "/addons" ) ) && S_ISREG( Mode( root + "/addons/metamod.vdf" ) ) )
			return root;
		incomplete = root;
	}
	if ( !incomplete.empty() )
		throw runtime_error( "Missing or redirected addons/metamod.vdf in " + incomplete );
	throw runtime_error( Missing );
}

string ReadDescriptor( const string &path )
{
	std::unique_ptr<FILE, decltype(&fclose)> file( fopen( path.c_str(), "rb" ), fclose );
	if ( !file )
		FileError( path );
	string data( 65537, 0 );
	data.resize( fread( data.data(), 1, data.size(), file.get() ) );
	if ( ferror( file.get() ) )
		FileError( path );
	if ( data.empty() || data.size() > 65536 )
		throw runtime_error( "Invalid descriptor size: " + path );
	return data;
}

string ResolveLibrary( string root, string relative )
{
	std::replace( relative.begin(), relative.end(), '\\', '/' );
	if ( relative.compare( 0, 7, "addons/" ) || relative.find_first_of( ":*?\"<>|\r\n\t" ) != string::npos )
		throw runtime_error( "Expected a relative path under addons." );

	for ( size_t start = 0; ; )
	{
		const auto end = relative.find( '/', start );
		string part = relative.substr( start, end - start );
		if ( part.empty() || part.back() == '.' || part.back() == ' ' )
			throw runtime_error( "Invalid path component in addons/metamod.vdf." );
		if ( end == string::npos )
		{
			const auto dot = part.rfind( '.' );
			if ( dot == string::npos )
				part += ".so";
			else if ( part.substr( dot ) != ".so" )
				throw runtime_error( "Expected a .so in addons/metamod.vdf." );
		}
		root += "/" + part;
		const mode_t mode = Mode( root );
		if ( end == string::npos ? !S_ISREG( mode ) : !S_ISDIR( mode ) )
			throw runtime_error( "Missing, invalid or redirected path: " + root );
		if ( end == string::npos )
			return root;
		start = end + 1;
	}
}
}

//-----------------------------------------------------------------------------
// Purpose: Resolve a single VSP factory from the active mod's Workshop library.
//-----------------------------------------------------------------------------
CreateInterfaceFn InitializeLauncher()
{
	const string mod = ModDirectory();
	PrintLauncherStatus( "VSP request for", mod.c_str() );
	const auto local = Mode( mod + "/addons/metamod.vdf" );
	if ( local && !S_ISDIR( local ) )
	{
		PrintLauncherStatus( "Deferring to local", "addons/metamod.vdf" );
		return nullptr;
	}

	const string root = FindXenbase( mod );
	const string library = ResolveLibrary( root, ParseMetamodVDF( ReadDescriptor( root + "/addons/metamod.vdf" ) ) );
	void *handle = dlopen( library.c_str(), RTLD_NOW | RTLD_LOCAL );
	if ( !handle )
		throw runtime_error( string( "Failed to load Xenbase: " ) + dlerror() );

	// dlsym can also return a dependency's factory. Require the selected ELF.
	void *symbol = dlsym( handle, "CreateInterface" );
	Dl_info owner{}, self{};
	struct stat expected{}, actual{};
	if ( !symbol || !dladdr( symbol, &owner ) || !dladdr( &Missing[0], &self ) ||
		owner.dli_fbase == self.dli_fbase || stat( library.c_str(), &expected ) ||
		stat( owner.dli_fname, &actual ) || expected.st_dev != actual.st_dev || expected.st_ino != actual.st_ino )
	{
		dlclose( handle );
		throw runtime_error( "Missing CreateInterface or recursive launcher in " + library );
	}
	// The VSP object must remain valid after the launcher is unloaded.
	PrintLauncherStatus( "Using MetaMod factory from", library.c_str() );
	return reinterpret_cast<CreateInterfaceFn>( symbol );
}

void ReportLauncherError( const char *message )
{
	fprintf( stderr, "mmlauncher.so: %s\n", message );
	using ErrorFn = void (*)( const char *, ... );
	void *tier = dlopen( "libtier0.so", RTLD_NOW | RTLD_NOLOAD );
	if ( tier )
	{
		auto error = reinterpret_cast<ErrorFn>( dlsym( tier, "Error" ) );
		if ( error )
			error( "mmlauncher.so: %s", message );
	}
	std::_Exit( EXIT_FAILURE );
}
