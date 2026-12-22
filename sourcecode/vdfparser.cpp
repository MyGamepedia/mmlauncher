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
#include "error.h"

#include <string_view>

static const wchar_t s_wszInvalidVDF[] = L"Failed to load Xenbase. Invalid addons\\metamod.vdf.";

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
		LauncherError( s_wszInvalidVDF );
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
		LauncherError( s_wszInvalidVDF );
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
		LauncherError( s_wszInvalidVDF );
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
			LauncherError( s_wszInvalidVDF );
		}

		SkipWhitespace( input );
		if ( nDepth == 0 && !_stricmp( key.c_str(), "file" ) )
		{
			if ( !library.empty() )
			{
				LauncherError( L"Duplicate file key in addons\\metamod.vdf." );
			}

			library = ReadToken( input );
			if ( library.empty() )
			{
				LauncherError( s_wszInvalidVDF );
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
std::wstring ParseMetamodVDF( const std::string &contents )
{
	std::string_view input( contents );
	if ( input.substr( 0, 3 ) == "\xEF\xBB\xBF" )
	{
		input.remove_prefix( 3 );
	}

	if ( input.find( '\0' ) != input.npos || _stricmp( ReadToken( input ).c_str(), "Plugin" ) )
	{
		LauncherError( s_wszInvalidVDF );
	}

	std::string library;
	ReadBlock( input, 0, library );
	SkipWhitespace( input );
	if ( !input.empty() || library.empty() )
	{
		LauncherError( s_wszInvalidVDF );
	}

	// UTF-8 never expands to more UTF-16 code units than input bytes.
	std::wstring path( library.size(), L'\0' );
	int nLength = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, library.data(),
		static_cast<int>( library.size() ), path.data(), static_cast<int>( path.size() ) );
	if ( !nLength )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, s_wszInvalidVDF );
	}

	path.resize( nLength );
	return path;
}
