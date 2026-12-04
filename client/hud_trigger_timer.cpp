#include "hud.h"
#include "utils.h"
#include "r_local.h"

//===========================================================================================
// diffusion - HUD for trigger_timer
//===========================================================================================

int CHudTriggerTimer::Init( void )
{
	m_iFlags |= HUD_ACTIVE;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudTriggerTimer::VidInit(void)
{
	message[0] = '\0';
	enabled = 0;
	return 1;
}

void CHudTriggerTimer::DrawTimerText( const bool bDrawFrame, const float y )
{
	// draw the timer message
	const int seconds = Q_max( (int)timer, 0 );
	char timer_text[32];
	Q_snprintf( timer_text, sizeof( timer_text ), "Time left: %02d:%02d", seconds / 60, seconds % 60 );

	// figure out text width using this hack
	int text_width = 0;
	const char *pText = timer_text;
	TTF_ResetUtf8State();
	while( *pText )
	{
		unsigned char c = *pText;
		text_width += TextMessageDrawChar( ScreenWidth + 1, ScreenHeight + 1, c, 0, 0, 0 );
		pText++;
	}

	const float x_start = ScreenWidth - text_width - 60;

	if( bDrawFrame )
		FillRoundedRGBA( x_start, y - 5, text_width + 30, TTF_GetCharHeight() + 10, 5, 0.314f, 0.314f, 0.314f, 0.8f );

	if( critical ) // less than 20% of time left
		DrawStringReverse( x_start + text_width + 15, y, timer_text, 255, 0, 0 );
	else
		DrawStringReverse( x_start + text_width + 15, y, timer_text, 70, 169, 255 );
}

int CHudTriggerTimer::Draw( float flTime )
{
	if( !enabled )
		return 1;
	
	if( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL )
		return 1;

	if( tr.time == tr.oldtime ) // paused
		return 1;

	if( CVAR_TO_BOOL( ui_is_active ) )
		return 1;

	const char *pText;
	int text_width;
	int total_text_width = 0;
	int total_lines = 0;
	const float Y_POS = ScreenHeight * 0.1f;

	// draw objective message
	// figure out text width using this hack
	if( message[0] != '\0' )
	{
		total_lines = 2; // add 2 lines - last text line, and empty line after the text
		text_width = 0;
		pText = message;
		TTF_ResetUtf8State();

		while( *pText )
		{
			unsigned char c = *pText;
			if( c == '\n' )
			{
				total_lines++;
				if( text_width > total_text_width )
					total_text_width = text_width;
				text_width = 0;
			}
			else
				text_width += TextMessageDrawChar( ScreenWidth + 1, ScreenHeight + 1, c, 0, 0, 0 );

			pText++;
		}

		if( text_width > total_text_width )
			total_text_width = text_width;

		// draw the frame first
		const float x_start = ScreenWidth - total_text_width - 60;
		FillRoundedRGBA( x_start, Y_POS - 5, total_text_width + 30, TTF_GetCharHeight() * (total_lines + 1) + 10, 5, 0.314f, 0.314f, 0.314f, 0.8f );

		// draw the message text
		// BUGBUG: with the new TTF fonts I can draw multiple lines with one call,
		// but the old WAD fonts won't respond to this - there will be a single line that will go off-screen
		// I'm not going to bother fixing it tbh (do you really want the old WAD fonts back?)
		DrawStringReverse( x_start + total_text_width + 15, Y_POS, message, 70, 169, 255 );

		DrawTimerText( false, Y_POS + (TTF_GetCharHeight() * total_lines) );
	}
	else // no message, just timer
	{
		DrawTimerText( true, Y_POS );
	}

	return 1;
}
