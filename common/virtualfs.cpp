#ifdef CLIENT_DLL
#include "hud.h"
#endif

#ifndef CLIENT_DLL
#include "extdll.h"
#endif

#include "const.h"
#include <mathlib.h>
#include <stringlib.h>
#include "virtualfs.h"

#ifndef va_copy
#define va_copy( dst, src )	((dst) = (src))	// pre-2013 MSVC
#endif

#define FS_MAX_MSG		(16 * 1024 * 1024)	// upper limit for one formatted message

CVirtualFS::CVirtualFS()
{
	m_iBuffSize = FS_MEM_BLOCK; // can be resized later
	m_pBuffer = new byte[m_iBuffSize];
	memset( m_pBuffer, 0, m_iBuffSize );
	m_iLength = m_iOffset = 0;
}

CVirtualFS::CVirtualFS( const byte *file, size_t size )
{
	m_pBuffer = NULL;
	m_iBuffSize = m_iOffset = m_iLength = 0;

	if( !file || !size || size == (size_t)-1 )
		return; // buffer will be allocated on first write

	m_iBuffSize = size + 1; // keep GetBuffer() null-terminated
	m_pBuffer = new byte[m_iBuffSize];
	memcpy( m_pBuffer, file, size );
	m_pBuffer[size] = 0;
	m_iLength = size;
}

CVirtualFS :: ~CVirtualFS()
{
	delete[] m_pBuffer;
}

// make sure the buffer can hold 'length' bytes plus a terminating zero
bool CVirtualFS::Reserve( size_t length )
{
	if( m_pBuffer && length < m_iBuffSize )
		return true;

	if( length >= (size_t)-1 - FS_MEM_BLOCK )
		return false;

	size_t newsize = length + FS_MEM_BLOCK;
	byte *newbuf = new byte[newsize];
	memset( newbuf, 0, newsize );

	if( m_pBuffer )
	{
		memcpy( newbuf, m_pBuffer, m_iLength );
		delete[] m_pBuffer;
	}

	m_pBuffer = newbuf;
	m_iBuffSize = newsize;

	return true;
}

bool CVirtualFS::IsInternal( const void *ptr ) const
{
	const byte *p = (const byte *)ptr;
	return m_pBuffer && p >= m_pBuffer && p < m_pBuffer + m_iBuffSize;
}

size_t CVirtualFS::Read( char *out, size_t size )
{
	if( !m_pBuffer || !out || !size )
		return 0;

	// check for enough room
	if( m_iOffset >= m_iLength )
		return 0; // hit EOF

	size_t read_size = 0;

	if( size <= m_iLength - m_iOffset )
	{
		memcpy( out, m_pBuffer + m_iOffset, size );
		m_iOffset += size;
		read_size = size;
	}
	else
	{
		size_t reduced_size = m_iLength - m_iOffset;
		memcpy( out, m_pBuffer + m_iOffset, reduced_size );
		m_iOffset += reduced_size;
		read_size = reduced_size;
	}

	return read_size;
}

size_t CVirtualFS::Write( const void *in, size_t size )
{
	if( !size ) return m_iLength;
	if( !in || size > (size_t)-1 - m_iOffset ) return (size_t)-1;

	// the source may point into our own buffer, which can be reallocated below
	byte *copy = NULL;

	if( IsInternal( in ) )
	{
		copy = new byte[size];
		memcpy( copy, in, size );
		in = copy;
	}

	if( !Reserve( m_iOffset + size ) )
	{
		delete[] copy;
		return (size_t)-1;
	}

	// write into buffer
	memcpy( m_pBuffer + m_iOffset, in, size );
	m_iOffset += size;

	if( m_iOffset > m_iLength )
		m_iLength = m_iOffset;

	delete[] copy;

	return m_iLength;
}

size_t CVirtualFS::Insert( const void *in, size_t size )
{
	if( !size ) return m_iLength;
	if( !in || size > (size_t)-1 - m_iLength ) return (size_t)-1;

	// the source may point into our own buffer, which is moved below
	byte *copy = NULL;

	if( IsInternal( in ) )
	{
		copy = new byte[size];
		memcpy( copy, in, size );
		in = copy;
	}

	if( !Reserve( m_iLength + size ) )
	{
		delete[] copy;
		return (size_t)-1;
	}

	// shift right part and insert
	memmove( m_pBuffer + m_iOffset + size, m_pBuffer + m_iOffset, m_iLength - m_iOffset );
	memcpy( m_pBuffer + m_iOffset, in, size );
	m_iOffset += size;
	m_iLength += size;

	delete[] copy;

	return m_iLength;
}

size_t CVirtualFS::Print( const char *message )
{
	return Write( message, Q_strlen( message ) );
}

size_t CVirtualFS::IPrint( const char *message )
{
	return Insert( message, Q_strlen( message ) );
}

size_t CVirtualFS::Printf( const char *fmt, ... )
{
	size_t result;
	va_list args;

	va_start( args, fmt );
	result = VPrintf( fmt, args );
	va_end( args );

	return result;
}

size_t CVirtualFS::IPrintf( const char *fmt, ... )
{
	size_t result;
	va_list args;

	va_start( args, fmt );
	result = IVPrintf( fmt, args );
	va_end( args );

	return result;
}

size_t CVirtualFS::VPrintf( const char *fmt, va_list ap )
{
	size_t	buff_size = FS_MSG_BLOCK;
	char *tempbuff;
	int	len;

	while( 1 )
	{
		tempbuff = new char[buff_size];

		// every attempt needs its own copy of the argument list
		va_list args;
		va_copy( args, ap );
		len = Q_vsnprintf( tempbuff, buff_size, fmt, args );
		va_end( args );

		if( len >= 0 && (size_t)len < buff_size )
			break;

		delete[] tempbuff;
		buff_size <<= 1;

		if( buff_size > FS_MAX_MSG )
			return (size_t)-1;
	}

	size_t result = Write( tempbuff, len );
	delete[] tempbuff;

	return result;
}

size_t CVirtualFS::IVPrintf( const char *fmt, va_list ap )
{
	size_t	buff_size = FS_MSG_BLOCK;
	char *tempbuff;
	int	len;

	while( 1 )
	{
		tempbuff = new char[buff_size];

		// every attempt needs its own copy of the argument list
		va_list args;
		va_copy( args, ap );
		len = Q_vsnprintf( tempbuff, buff_size, fmt, args );
		va_end( args );

		if( len >= 0 && (size_t)len < buff_size )
			break;

		delete[] tempbuff;
		buff_size <<= 1;

		if( buff_size > FS_MAX_MSG )
			return (size_t)-1;
	}

	size_t result = Insert( tempbuff, len );
	delete[] tempbuff;

	return result;
}

int CVirtualFS::Getc( void )
{
	char c;

	if( !Read( &c, 1 ) )
		return EOF;
	return (byte)c;
}

int CVirtualFS::Gets( char *string, size_t size )
{
	size_t	end = 0;
	int	c;

	if( !string || !size )
		return EOF;

	while( 1 )
	{
		c = Getc();

		if( c == '\r' || c == '\n' || c < 0 )
			break;

		if( end < size - 1 )
			string[end++] = c;
	}

	string[end] = 0;

	// remove \n following \r
	if( c == '\r' )
	{
		int next = Getc();

		if( next == '\n' )
			c = next;
		else if( next != EOF )
			Seek( (size_t)-1, SEEK_CUR ); // rewind
	}

	return c;
}

int CVirtualFS::Seek( size_t offset, int whence )
{
	// Compute the file offset
	switch( whence )
	{
	case SEEK_CUR:
		offset += m_iOffset;
		break;
	case SEEK_SET:
		break;
	case SEEK_END:
		offset += m_iLength;
		break;
	default:
		return -1;
	}

	// offset is unsigned: a negative result wraps around and is rejected here too
	if( offset > m_iLength )
		return -1;

	m_iOffset = offset;

	return 0;
}