/*  ammod.h

This file is part of a program that implements a Software-Defined Radio.

Copyright (C) 2013, 2017 Warren Pratt, NR0V

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

The author can be reached by email at  

warren@wpratt.com

*/

#include "comm.h"

// VA2CST - AM carrier control - begin
// Recalculate the envelope follower smoothing coefficients from the times and sample rate
static void calc_cc_ammod (AMMOD a)
{
	double r = (a->rate > 0) ? (double)a->rate : 48000.0;
	a->cc_att_coef = (a->cc_attack  > 0.0) ? exp (-1.0 / (r * a->cc_attack))  : 0.0;
	a->cc_rel_coef = (a->cc_release > 0.0) ? exp (-1.0 / (r * a->cc_release)) : 0.0;
}
// VA2CST - AM carrier control - end

AMMOD create_ammod (int run, int mode, int size, double* in, double* out, double c_level)
{
	AMMOD a = (AMMOD) malloc0 (sizeof (ammod));
	a->run = run;
	a->mode = mode;
	a->size = size;
	a->in = in;
	a->out = out;
	a->c_level = c_level;
	a->a_level = 1.0 - a->c_level;
	a->mult = 1.0 / sqrt (2.0);
	// VA2CST - AM asymmetry - begin
	a->asym_run = 0;
	a->pos_peak = 1.5;
	a->neg_limit = 0.95;
	// VA2CST - AM asymmetry - end
	// VA2CST - AM carrier control - begin
	a->cc_mode = 0;
	a->cc_depth = 1.0 - pow (10.0, -3.0 / 20.0);	// 3 dB
	a->cc_attack = 0.005;	// 5 ms
	a->cc_release = 0.300;	// 300 ms
	a->cc_env = 0.0;
	a->rate = 48000;	// updated by setSamplerate_ammod() and the setters
	calc_cc_ammod (a);
	// VA2CST - AM carrier control - end
	return a;
}

void destroy_ammod (AMMOD a)
{
	_aligned_free (a);
}

void flush_ammod (AMMOD a)
{
	// VA2CST - AM carrier control - begin
	a->cc_env = 0.0;
	// VA2CST - AM carrier control - end
}

void xammod (AMMOD a)
{
	if (a->run)
	{
		int i;
		switch (a->mode)
		{
		case 0:	// AM
			// VA2CST - AM asymmetry - begin (asymmetric path, original code kept in else branch)
			if (a->asym_run || a->cc_mode)	// VA2CST - AM carrier control: also enter for carrier control
			{
				for (i = 0; i < a->size; i++)
				{
					double x = a->in[2 * i + 0];
					double s, env;
					double c = a->c_level;		// effective carrier for this sample
					// VA2CST - AM carrier control - begin
					if (a->cc_mode)
					{
						// Envelope follower on the audio: fast attack, slow release
						double ax = fabs (x);
						double e;
						if (ax > a->cc_env)
							a->cc_env = a->cc_att_coef * a->cc_env + (1.0 - a->cc_att_coef) * ax;
						else
							a->cc_env = a->cc_rel_coef * a->cc_env + (1.0 - a->cc_rel_coef) * ax;
						e = (a->cc_env > 1.0) ? 1.0 : a->cc_env;
						if (a->cc_mode == 1)
							c *= 1.0 - a->cc_depth * e;			// AMC: carrier down on loud audio
						else
							c *= 1.0 - a->cc_depth * (1.0 - e);	// DCC: carrier down on silence
					}
					// VA2CST - AM carrier control - end
					// Same scaling as the original AM path (c_level + a_level * x),
					// so the negative side matches "Off" exactly until the limit.
					s = a->a_level * x;
					if (a->asym_run && x >= 0.0)
						s *= a->pos_peak;		// positive half: expanded by pos_peak
					else if (s < -a->neg_limit * c)
						s = -a->neg_limit * c;	// negative half: never below (1 - neg_limit) of the (effective) carrier
					env = c + s;
					// Safety clamp: never exceed full scale or go below zero
					if (env > 1.0) env = 1.0;
					if (env < 0.0) env = 0.0;
					a->out[2 * i + 0] = a->out[2 * i + 1] = a->mult * env;
				}
			}
			else
			{
				for (i = 0; i < a->size; i++)
					a->out[2 * i + 0] = a->out[2 * i + 1] = a->mult * (a->c_level + a->a_level * a->in[2 * i + 0]);
			}
			// VA2CST - AM asymmetry - end
			break;
		case 1:	// DSB
			for (i = 0; i < a->size; i++)
				a->out[2 * i + 0] = a->out[2 * i + 1] = a->mult * a->in[2 * i + 0];
			break;
		case 2:	// SSB w/Carrier
			for (i = 0; i < a->size; i++)
			{
				a->out[2 * i + 0] = a->mult * a->c_level + a->a_level * a->in[2 * i + 0];
				a->out[2 * i + 1] = a->mult * a->c_level + a->a_level * a->in[2 * i + 1];
			}
			break;
		}
	}
	else if (a->in != a->out)
		memcpy (a->out, a->in, a->size * sizeof (complex));
}

void setBuffers_ammod (AMMOD a, double* in, double* out)
{
	a->in = in;
	a->out = out;
}

void setSamplerate_ammod (AMMOD a, int rate)
{
	// VA2CST - AM carrier control - begin
	a->rate = rate;
	calc_cc_ammod (a);
	// VA2CST - AM carrier control - end
}

void setSize_ammod (AMMOD a, int size)
{
	a->size = size;
}

/********************************************************************************************************
*																										*
*											TXA Properties												*
*																										*
********************************************************************************************************/

PORT void
SetTXAAMCarrierLevel (int channel, double c_level)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->c_level = c_level;
	txa[channel].ammod.p->a_level = 1.0 - c_level;
	LeaveCriticalSection (&ch[channel].csDSP);
}

// VA2CST - AM asymmetry - begin
PORT void
SetTXAAMAsymRun (int channel, int run)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->asym_run = run;
	LeaveCriticalSection (&ch[channel].csDSP);
}

PORT void
SetTXAAMAsymPosPeak (int channel, double pos_peak)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->pos_peak = pos_peak;
	LeaveCriticalSection (&ch[channel].csDSP);
}

PORT void
SetTXAAMAsymNegLimit (int channel, double neg_limit)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->neg_limit = neg_limit;
	LeaveCriticalSection (&ch[channel].csDSP);
}
// VA2CST - AM asymmetry - end

// VA2CST - AM carrier control - begin
PORT void
SetTXAAMCarrierCtrlMode (int channel, int mode)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->cc_mode = mode;
	txa[channel].ammod.p->cc_env = 0.0;
	LeaveCriticalSection (&ch[channel].csDSP);
}

PORT void
SetTXAAMCarrierCtrlDepth (int channel, double depth_db)
{
	EnterCriticalSection (&ch[channel].csDSP);
	// dB of carrier reduction -> linear fraction removed (3 dB -> 0.292)
	txa[channel].ammod.p->cc_depth = 1.0 - pow (10.0, -depth_db / 20.0);
	LeaveCriticalSection (&ch[channel].csDSP);
}

PORT void
SetTXAAMCarrierCtrlAttack (int channel, double attack_ms)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->cc_attack = attack_ms / 1000.0;
	txa[channel].ammod.p->rate = ch[channel].dsp_rate;
	calc_cc_ammod (txa[channel].ammod.p);
	LeaveCriticalSection (&ch[channel].csDSP);
}

PORT void
SetTXAAMCarrierCtrlRelease (int channel, double release_ms)
{
	EnterCriticalSection (&ch[channel].csDSP);
	txa[channel].ammod.p->cc_release = release_ms / 1000.0;
	txa[channel].ammod.p->rate = ch[channel].dsp_rate;
	calc_cc_ammod (txa[channel].ammod.p);
	LeaveCriticalSection (&ch[channel].csDSP);
}
// VA2CST - AM carrier control - end
