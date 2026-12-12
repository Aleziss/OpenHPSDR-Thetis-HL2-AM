/*  ammod.h

This file is part of a program that implements a Software-Defined Radio.

Copyright (C) 2013 Warren Pratt, NR0V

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

#ifndef _ammod_h
#define _ammod_h

typedef struct _ammod
{
	int run;
	int mode;
	int size;
	double* in;
	double* out;
	double c_level;
	double a_level;
	double mult;
	// VA2CST - AM asymmetry - begin
	int    asym_run;     // asymmetric AM enable
	double pos_peak;     // positive peak modulation (1.0 = 100%, 1.5 = 150%)
	double neg_limit;    // negative modulation limit (0.95 = 95%)
	// VA2CST - AM asymmetry - end
	// VA2CST - AM carrier control - begin
	int    cc_mode;      // carrier control: 0 = off, 1 = AMC (reduce on loud audio), 2 = DCC (reduce on silence)
	double cc_depth;     // max carrier reduction, linear fraction (3 dB -> 0.292)
	double cc_attack;    // envelope attack time (s)
	double cc_release;   // envelope release time (s)
	double cc_att_coef;  // attack smoothing coefficient
	double cc_rel_coef;  // release smoothing coefficient
	double cc_env;       // envelope follower state (0..1)
	int    rate;         // sample rate (Hz)
	// VA2CST - AM carrier control - end
}ammod, *AMMOD;

extern AMMOD create_ammod (int run, int mode, int size, double* in, double* out, double c_level);

extern void destroy_ammod (AMMOD a);

extern void flush_ammod (AMMOD a);

extern void xammod (AMMOD a);

extern void setBuffers_ammod (AMMOD a, double* in, double* out);

extern void setSamplerate_ammod (AMMOD a, int rate);

extern void setSize_ammod (AMMOD a, int size);

// TXA Properties

extern __declspec (dllexport) void SetTXAAMCarrierLevel (int channel, double c_level);

// VA2CST - AM asymmetry - begin
extern __declspec (dllexport) void SetTXAAMAsymRun (int channel, int run);

extern __declspec (dllexport) void SetTXAAMAsymPosPeak (int channel, double pos_peak);

extern __declspec (dllexport) void SetTXAAMAsymNegLimit (int channel, double neg_limit);
// VA2CST - AM asymmetry - end

// VA2CST - AM carrier control - begin
extern __declspec (dllexport) void SetTXAAMCarrierCtrlMode (int channel, int mode);

extern __declspec (dllexport) void SetTXAAMCarrierCtrlDepth (int channel, double depth_db);

extern __declspec (dllexport) void SetTXAAMCarrierCtrlAttack (int channel, double attack_ms);

extern __declspec (dllexport) void SetTXAAMCarrierCtrlRelease (int channel, double release_ms);
// VA2CST - AM carrier control - end

#endif