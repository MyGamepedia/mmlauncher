//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Read the Plugin/file subset of Valve KeyValues without linking tier1.
//
// Copyright (C) 2026 MyGamepedia
//
// This file is part of Metamod:Source Workshop Launcher.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.
//
// Additional permission under GNU GPL version 3, section 7:
// See EXCEPTION for linking with Source Engine and game modules.
//
//=============================================================================//

#include "vdfparser.h"
#if defined(__linux__)
#include <strings.h>
#include <stdexcept>
#define CompareKey strcasecmp
#define VDF_TEXT(value) value
[[noreturn]] static void LauncherError( const char *message )
{
	throw std::runtime_error( message );
}
#else
#include "error.h"
#define CompareKey _stricmp
#define VDF_TEXT(value) L##value
#endif

#include <string_view>

static constexpr auto InvalidVDF = VDF_TEXT("Failed to load Xenbase. Invalid addons\\metamod.vdf.");

//-----------------------------------------------------------------------------
// Purpose: Skip whitespace and line comments between KeyValues tokens.
//-----------------------------------------------------------------------------
static void SkipWhitespace( std::string_view &input )
{
	while ( !input.empty() )
	{
		if ( input.substr( 0, 2 ) == "//" )
		{
			size_t iEnd = input.find_first_of( "\r\n" );
			input.remove_prefix( iEnd == input.npos ? input.size() : iEnd );
		}
		else if ( static_cast<unsigned char>( input.front() ) <= ' ' )
		{
			input.remove_prefix( 1 );
		}
		else
		{
			break;
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Consume one quoted or bare token. Backslashes in paths stay literal.
//-----------------------------------------------------------------------------
static std::string ReadToken( std::string_view &input )
{
	SkipWhitespace( input );
	if ( input.empty() || input.front() == '{' || input.front() == '}' )
	{
		LauncherError( InvalidVDF );
	}

	bool bQuoted = input.front() == '"';
	if ( bQuoted )
	{
		input.remove_prefix( 1 );
	}

	size_t nLength = 0;
	while ( nLength < input.size() )
	{
		char ch = input[ nLength ];
		if ( ch == '"' || ( !bQuoted && ( static_cast<unsigned char>( ch ) <= ' ' ||
			ch == '{' || ch == '}' || input.substr( nLength, 2 ) == "//" ) ) )
		{
			break;
		}

		++nLength;
	}

	if ( bQuoted && nLength == input.size() )
	{
		LauncherError( InvalidVDF );
	}

	std::string token( input.substr( 0, nLength ) );
	input.remove_prefix( nLength + ( bQuoted ? 1 : 0 ) );
	return token;
}

//-----------------------------------------------------------------------------
// Purpose: Validate nested blocks without treating their file keys as plugins.
//-----------------------------------------------------------------------------
static void ReadBlock( std::string_view &input, int nDepth, std::string &library )
{
	SkipWhitespace( input );
	if ( nDepth > 32 || input.empty() || input.front() != '{' )
	{
		LauncherError( InvalidVDF );
	}

	input.remove_prefix( 1 );
	for ( ;; )
	{
		SkipWhitespace( input );
		if ( !input.empty() && input.front() == '}' )
		{
			input.remove_prefix( 1 );
			return;
		}

		std::string key = ReadToken( input );
		if ( key.empty() )
		{
			LauncherError( InvalidVDF );
		}

		SkipWhitespace( input );
		if ( nDepth == 0 && !CompareKey( key.c_str(), "file" ) )
		{
			if ( !library.empty() )
			{
				LauncherError( VDF_TEXT("Duplicate file key in addons\\metamod.vdf.") );
			}

			library = ReadToken( input );
			if ( library.empty() )
			{
				LauncherError( InvalidVDF );
			}
		}
		else if ( !input.empty() && input.front() == '{' )
		{
			ReadBlock( input, nDepth + 1, library );
		}
		else
		{
			ReadToken( input );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Accept one Plugin block with a unique, non-empty UTF-8 file value.
//-----------------------------------------------------------------------------
LibraryPath ParseMetamodVDF( const std::string &contents )
{
	std::string_view input( contents );
	if ( input.substr( 0, 3 ) == "\xEF\xBB\xBF" )
	{
		input.remove_prefix( 3 );
	}

	if ( input.find( '\0' ) != input.npos || CompareKey( ReadToken( input ).c_str(), "Plugin" ) )
	{
		LauncherError( InvalidVDF );
	}

	std::string library;
	ReadBlock( input, 0, library );
	SkipWhitespace( input );
	if ( !input.empty() || library.empty() )
	{
		LauncherError( InvalidVDF );
	}

#if defined(__linux__)
	// Validate the file token without changing the game's locale. The first
	// continuation byte excludes overlong forms, surrogates and values > U+10FFFF.
	for ( size_t i = 0; i < library.size(); )
	{
		const unsigned char lead = library[i++];
		if ( lead < 0x80 )
			continue;
		const size_t count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
		if ( lead < 0xc2 || lead > 0xf4 || library.size() - i < count )
			LauncherError( "Invalid UTF-8 in addons/metamod.vdf." );
		const unsigned char next = library[i];
		if ( ( lead == 0xe0 && next < 0xa0 ) || ( lead == 0xed && next >= 0xa0 ) ||
			( lead == 0xf0 && next < 0x90 ) || ( lead == 0xf4 && next >= 0x90 ) )
			LauncherError( "Invalid UTF-8 in addons/metamod.vdf." );
		for ( size_t j = 0; j < count; ++j )
		{
			if ( ( library[i++] & 0xc0 ) != 0x80 )
				LauncherError( "Invalid UTF-8 in addons/metamod.vdf." );
		}
	}
	return library;
#else
	// UTF-8 never expands to more UTF-16 code units than input bytes.
	std::wstring path( library.size(), L'\0' );
	int nLength = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, library.data(),
		static_cast<int>( library.size() ), path.data(), static_cast<int>( path.size() ) );
	if ( !nLength )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, InvalidVDF );
	}

	path.resize( nLength );
	return path;
#endif
}
