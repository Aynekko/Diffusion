#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "r_local.h"
#include "keydefs.h"

/*
====================================================================================
--- funny experiments! (^_^) ---
The only purpose of this whole thing here is to show a fixed-sized window
with a fixed-sized CLOSE button, and a text of any kind.
Player reads the text and closes the window, that's all there is to it.
The texts are taken from titles.txt or fed by MOTD from server.
====================================================================================
*/

char Note[255];
float active_button_alpha = 0;
float text_start_x = 0;
float text_start_y = 0;
int text_frame_width = 0;
const char *BtnText = NULL;
int BtnTextWidth;

#define FRAME_WIDTH 666
#define FRAME_HEIGHT 666
#define BUTTON_HEIGHT 50

DECLARE_MESSAGE( m_PseudoGUI, ShowNote );

static int MeasureLine( const char *s )
{
	int w = 0;

	TTF_ResetUtf8State();

	while( *s && *s != '\n' )
	{
		unsigned char c = *s++;
		if( c == '\r' ) continue;
		w += TextMessageDrawChar( ScreenWidth + 1, ScreenHeight + 1, c, 0, 0, 0 );
	}

	return w;
}

bool CPseudoGUI::CloseWindow( int keynum, const char *pszCurrentBinding )
{
	bool bClose = true;

	if( keynum == K_MOUSE1 || !Q_strcmp( pszCurrentBinding, "+attack" ) )
	{
		if( !DotInRect( &rClose, gHUD.m_Cursor.x, gHUD.m_Cursor.y ) )
			bClose = false;
	}

	if( bClose )
	{
		// close the window
		m_iFlags &= ~HUD_ACTIVE;
		curText = NULL;
		m_szMOTD[0] = '\0'; // terminate motd too
		scr_bDragging = false;
	}

	return bClose;
}

bool CPseudoGUI::DotInRect( rectangle_t *rect, int x, int y )
{
	if( !rect )
		return false;
	
	if( x < rect->x )
		return false;

	if( x > rect->x + rect->w )
		return false;

	if( y < rect->y )
		return false;

	if( y > rect->y + rect->h )
		return false;

	return true;
}

int CPseudoGUI::Init( void )
{
	HOOK_MESSAGE( ShowNote );
	m_szMOTD[0] = '\0';
	curText = NULL;
	scr_bDragging = false;
	gHUD.AddHudElem( this );
	return 1;
}

int CPseudoGUI::VidInit( void )
{
	m_iFlags = 0;
	active_button_alpha = 0;
	m_szMOTD[0] = '\0';
	curText = NULL;
	scrolled_lines = 0;
	scr_bDragging = false;

	// init frame
	RefreshFrame();

	return 1;
}

int CPseudoGUI::MsgFunc_ShowNote( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pszName, pbuf, iSize );
	Q_strncpy( Note, READ_STRING(), sizeof( Note ));
	END_READ();

	Enable();

	return 1;
}

void CPseudoGUI::RefreshFrame( int text_width )
{
	border = 60 * gHUD.fScale;

	const float base_frame_width = FRAME_WIDTH * gHUD.fScale;
	const float new_frame_width = border + text_width + border;

	rFrame.w = (new_frame_width > base_frame_width) ? new_frame_width : base_frame_width;
	rFrame.h = FRAME_HEIGHT * gHUD.fScale;
	rFrame.x = (ScreenWidth / 2) - (rFrame.w / 2);
	rFrame.y = (ScreenHeight / 2) - (rFrame.h / 2);
	rFrame.r = rFrame.g = rFrame.b = 80.f / 255.f;
	rFrame.a = 0.8f;

	rClose.w = rFrame.w * 0.5f;
	rClose.h = BUTTON_HEIGHT * gHUD.fScale;
	rClose.x = rFrame.x + (rFrame.w / 2) - (rClose.w / 2);
	rClose.y = (rFrame.y + rFrame.h) - rClose.h - 20 * gHUD.fScale; // frame bottom - button height - 20

	BtnText = NULL;
	client_textmessage_t *MsgClose = TextMessageGet( "BTTN_CLOSE" );
	if( MsgClose )
	{
		// we need to count the length to figure out the coordinates...
		BtnText = MsgClose->pMessage;
		BtnTextWidth = MeasureLine( BtnText );
		rClose.w = BtnTextWidth + 300 * gHUD.fScale;
		rClose.x = rFrame.x + (rFrame.w / 2) - (rClose.w / 2);
	}

	text_start_x = rFrame.x + border;
	text_start_y = rFrame.y + border;
	text_frame_width = rFrame.w - border - border;
}

//==============================================================================
// setup the message here to not do some calculations every frame
// this can also be called from motd.cpp
//==============================================================================
void CPseudoGUI::Enable( void )
{
	// is it MOTD?
	if( m_szMOTD[0] != '\0' )
	{
		curText = m_szMOTD;
	}
	else
	{
		client_textmessage_t *tmp = TextMessageGet( Note );
		if( !tmp )
		{
			ConPrintf( "^1Error:^7 Couldn't get message \"%s\" from titles.txt\n", Note );
			return;
		}

		curText = tmp->pMessage;
	}

	// Count lines
	num_lines = 1;
	const char *tmp_text = curText;
	int width = 0;
	int totaltextWidth = 0;

	TTF_ResetUtf8State();

	while( *tmp_text )
	{
		if( *tmp_text == '\n' )
		{
			num_lines++;
			if( width > totaltextWidth )
				totaltextWidth = width;
			width = 0;
			TTF_ResetUtf8State();
		}
		else
		{
			unsigned char c = *tmp_text; // note: this is important! always use this, don't just put *tmp_text into TextMessageDrawChar, it won't get width correctly!
			width += TextMessageDrawChar( ScreenWidth + 1, ScreenHeight + 1, c, 0, 0, 0 );
		}
		tmp_text++;
	}

	// check last line width
	if( width > totaltextWidth )
		totaltextWidth = width;
	
	totaltextWidth += 5; // add a bit

	RefreshFrame( totaltextWidth );

	m_iFlags |= HUD_ACTIVE;
	active_button_alpha = 0;
	scrolled_lines = 0;
	scr_bDragging = false;
	UpdateScroll();

	// set cursor position to a plausible place
	gEngfuncs.pfnSetMousePos( gEngfuncs.GetWindowCenterX(), gEngfuncs.GetWindowCenterY() + ScreenHeight * 0.15f );
}

int CPseudoGUI::Draw( float flTime )
{
	// not in paused
	if( tr.time == tr.oldtime )
		return 1;

	if( !gHUD.m_Cursor.GetMousePosition() )
		return 1;

	if( curText == NULL )
		return 1;

	UpdateScroll(); // this update needed here because it catches mousewheel movement

	if( scr_bDragging )
	{
		if( scr_iMaxScroll > 0 )
		{
			float travel = rTrack.h - rHandle.h;
			float pos = gHUD.m_Cursor.y - scr_flDragGrab - rTrack.y;
			float frac = (travel > 0) ? bound( 0.0f, pos / travel, 1.0f ) : 0.0f;
			scrolled_lines = (int)(frac * scr_iMaxScroll + 0.5f);
			UpdateScroll();
		}
		else
			scr_bDragging = false;
	}

	// draw darken frame
	FillRoundedRGBA( rFrame.x, rFrame.y, rFrame.w, rFrame.h, 20, rFrame.r, rFrame.g, rFrame.b, rFrame.a );

	// draw black background for text
	const float bord_from_below = rClose.h + 40 * gHUD.fScale;
	const float bord1 = 15 * gHUD.fScale;
	gEngfuncs.pfnFillRGBABlend( text_start_x - bord1, text_start_y - bord1, text_frame_width + bord1 * 2.0f, rFrame.h - border - bord_from_below + bord1, 0, 0, 0, 100 );
	const float bord2 = 10 * gHUD.fScale;
	gEngfuncs.pfnFillRGBABlend( text_start_x - bord2, text_start_y - bord2, text_frame_width + bord2 * 2.0f, rFrame.h - border - bord_from_below + bord2 * 0.5f, 0, 0, 0, 100 );

	// draw text
	MessageDraw( curText, text_start_x, text_start_y );

	// draw "Close" button
	rClose.r = rClose.g = rClose.b = 0.1f;// 25 / 255;
	rClose.a = 0.75f;

	// inactive button
	FillRoundedRGBA( rClose.x, rClose.y, rClose.w, rClose.h, 10, rClose.r, rClose.g, rClose.b, rClose.a );

	// active button
	if( DotInRect( &rClose, gHUD.m_Cursor.x, gHUD.m_Cursor.y ) )
		active_button_alpha = CL_UTIL_Approach( 1.0f, active_button_alpha, 10 * g_fFrametime );
	else
		active_button_alpha = CL_UTIL_Approach( 0.0f, active_button_alpha, 10 * g_fFrametime );

	rClose.r = 0.275f;// 70 / 255;
	rClose.g = 0.663f;// 169 / 255;
	rClose.b = 1.0f;
	rClose.a = active_button_alpha;

	if( active_button_alpha > 0 )
		FillRoundedRGBA( rClose.x, rClose.y, rClose.w, rClose.h, 10, rClose.r, rClose.g, rClose.b, rClose.a );

	// draw "close" text
	if( BtnText )
		DrawString( rClose.x + (rClose.w / 2) - (BtnTextWidth / 2), rClose.y + (rClose.h / 2) - (TTF_GetCharHeight() / 2), BtnText, 255, 255, 255 );

	// draw cursor last
	gHUD.m_Cursor.DrawCursor();

	return 1;
}

void CPseudoGUI::MessageDraw( const char *pText, int x, int y )
{
	const int ch = TTF_GetCharHeight();
	const int first = scrolled_lines;
	const int last = first + scr_iVisibleLines;
	const char *p = pText;
	int tmp_y = y;

	for( int i = 0; i < num_lines && i < last; i++ )
	{
		const char *pLineStart = p;

		while( *p && *p != '\n' )
			p++;

		const int lineLength = p - pLineStart;

		if( *p == '\n' )
			p++;

		if( i < first )
			continue;

		TTF_ResetUtf8State();
		int tmp_x = x;

		for( int j = 0; j < lineLength; j++ )
		{
			unsigned char c = (unsigned char)pLineStart[j];
			if( c == '\r' ) continue;
			if( tmp_x >= 0 && tmp_y >= 0 && tmp_x <= ScreenWidth )
				tmp_x += TextMessageDrawChar( tmp_x, tmp_y, c, 255, 255, 255 );
		}

		tmp_y += ch;
	}

	TTF_FlushText();

	if( scr_iMaxScroll > 0 )
	{
		pglEnable( GL_MULTISAMPLE_ARB );
		FillRoundedRGBA( rTrack.x, rTrack.y, rTrack.w, rTrack.h, 2, 0.1f, 0.1f, 0.1f, 0.8f );

		// brighter while hovered or dragged
		float v = (scr_bDragging || DotInRect( &rHandle, gHUD.m_Cursor.x, gHUD.m_Cursor.y )) ? 0.7f : 0.5f;
		FillRoundedRGBA( rHandle.x, rHandle.y, rHandle.w, rHandle.h, 2, v, v, v, 0.8f );
		pglDisable( GL_MULTISAMPLE_ARB );
	}
}

//===========================================================================================
// scrolling with mouse cursor
//===========================================================================================
void CPseudoGUI::UpdateScroll( void )
{
	const int ch = TTF_GetCharHeight();
	const float areaH = (rClose.y - 20 * gHUD.fScale) - text_start_y;

	scr_iVisibleLines = (ch > 0) ? (int)(areaH / ch) : 1;
	if( scr_iVisibleLines < 1 ) scr_iVisibleLines = 1;

	scr_iMaxScroll = num_lines - scr_iVisibleLines;
	if( scr_iMaxScroll < 0 ) scr_iMaxScroll = 0;

	scrolled_lines = bound( 0, scrolled_lines, scr_iMaxScroll );

	rTrack.w = (int)(20 * gHUD.fScale + 0.5f);
	rTrack.x = (int)(rFrame.x + rFrame.w - ((border - 15 * gHUD.fScale) * 0.5f) - rTrack.w * 0.5f + 0.5f);
	rTrack.y = (int)(text_start_y + 0.5f);
	rTrack.h = (int)(areaH + 0.5f);

	if( scr_iMaxScroll > 0 )
	{
		int hh = (int)(rTrack.h * (float)scr_iVisibleLines / (float)num_lines + 0.5f);
		const int minH = (int)(20 * gHUD.fScale + 0.5f);
		if( hh < minH ) hh = minH;

		const int travel = (int)rTrack.h - hh;

		rHandle.x = rTrack.x;
		rHandle.w = rTrack.w;
		rHandle.h = hh;
		rHandle.y = rTrack.y + (int)(travel * ((float)scrolled_lines / (float)scr_iMaxScroll) + 0.5f);
	}
}

bool CPseudoGUI::MouseDown( void )
{
	if( !(m_iFlags & HUD_ACTIVE) || !curText )
		return false;

	UpdateScroll();

	if( scr_iMaxScroll > 0 )
	{
		if( DotInRect( &rHandle, gHUD.m_Cursor.x, gHUD.m_Cursor.y ) )
		{
			scr_bDragging = true;
			scr_flDragGrab = gHUD.m_Cursor.y - rHandle.y;
			return true;
		}

		if( DotInRect( &rTrack, gHUD.m_Cursor.x, gHUD.m_Cursor.y ) )
		{
			// click on the track: page up/down
			scrolled_lines += (gHUD.m_Cursor.y < rHandle.y) ? -scr_iVisibleLines : scr_iVisibleLines;
			UpdateScroll();
			return true;
		}
	}

	return true;
}

void CPseudoGUI::MouseUp( void )
{
	scr_bDragging = false;
}