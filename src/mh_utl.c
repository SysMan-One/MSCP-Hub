#define	__MODULE__	"MHUTL"
#define	__IDENT__	"X.01-25ECO09"
#define	__REV__		"1.25.9"

/*
**++
**
**  FACILITY:	MSCPHUB - MSCP disk server for OpenVMS nodes, over NISCA
**
**  MODULE:	mh_utl.c
**
**  ABSTRACT:	Service routines shared by the modules of the facility: the
**		message catalogue, the OpenVMS time, conversions of the
**		hexadecimal and MAC address notations.
**
**  DESCRIPTION: Diagnostics of interest to the developer go to $LOG_FAO with an
**		explicit STS$K_* severity; those of interest to the operator
**		are signalled by $MHMSG in the OpenVMS format, e.g.
**
**		    %MSCPHUB-F-IDCLASH, node ALPHA1 (08-00-2B-E5-40-01) uses system ID ...
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  17-OCT-2026
**
**  MODIFICATION HISTORY:
**
**		20-OCT-2026	RRL	X01-10 : Initial public version.
**		20-OCT-2026	RRL	X01-12 : MISALIGN.
**		20-OCT-2026	RRL	X01-13 : BKSTATS: the sectors an RMW reads.
**		20-OCT-2026	RRL	X01-14 : BKSTATS: a model of a cache of the last 2, 16, 128,
**						512 sectors written.
**		20-OCT-2026	RRL	X01-14 : a cache of the 128 sectors last written: an RMW
**						reads only the edges it does not find there.
**		21-OCT-2026	RRL	X01-15 : ZERO of a file up to 1 MB: zeros written, not
**						fallocate (unwritten extents); BKSTATS counts ZERO.
**		21-OCT-2026	RRL	X01-15 : a file O_DIRECT if it can (NODIRECT if not).
**		22-OCT-2026	RRL	X01-17 : the messages of the statistics and of MHMON.
**		24-OCT-2026	RRL	X01-20 : JUMBO, RCVBUF.
**		25-OCT-2026	RRL	X01-21 : SOLICIT.
**		25-OCT-2026	RRL	X01-22 : SATCFG, MOPVOL, MOPLOAD, MOPFAIL, MOPSTATS.
**		24-NOV-2026	CLD	X.01-25 : SATIPCFG, IPCFG, BOOTP, TFTPLOAD, TFTPFAIL, TFTPSTATS.
**		29-NOV-2026	RRL	X.01-25ECO01 : the digits are read by the $SCAN_FAO of StarLet
**					1.9.1: mh$hex2bin() by "!2XB[#]" (s_mh$xdigit() is gone, the
**					language is the same); mh$hms(), the hh:mm[:ss] of /ENDING of
**					MHMON (was sscanf() there); mh$scanerr(), the column of a
**					refused text to the log.  mh$hex2bin scans into a local
**					area, copies it on success and clears it (explicit_bzero:
**					/AUTHORIZE is the password hash of the cluster).
**		 1-DEC-2026	RRL	X.01-25ECO09 : mh$tz_set(), the digits of [+|-]hh[:mm], are read by the
**					$SCAN_FAO (were two hand-made digit loops); the forms accepted are the same.
**
**--
*/

#include	<time.h>
#include	<errno.h>
#include	<unistd.h>
#include	<string.h>
#include	<strings.h>
#include	<stdio.h>
#include	<stdlib.h>

#include	"mh_def.h"

/*
**  The catalogue, in the form UTIL$INIMSG takes; NOT const - UTIL$INIMSG
**  sorts it in place.  The parameters are named A_ on purpose: a designated
**  initializer is macro-expanded like anything else.
*/
#define	$MHREC(a_sts, a_txt)	{ .sts = (int) (a_sts), .textl = (unsigned char) (sizeof(a_txt) - 1), .text = a_txt }

static	EMSG_RECORD	s_msgtab [] = {
	$MHREC(MH$_NORMAL,	"NORMAL, normal successful completion"),
	$MHREC(MH$_STARTUP,	"STARTUP, MSCPHUB !AZ, node !AZ, system ID !UL, group !UL, on !AZ (!AZ)"),
	$MHREC(MH$_LISTEN,	"LISTEN, listening !UL second!%S before announcing the node"),
	$MHREC(MH$_ANNOUNCE,	"ANNOUNCE, node !AZ !AZ on !AZ, !UL other node!%S seen in group !UL"),
	$MHREC(MH$_SHUTDOWN,	"SHUTDOWN, signal !UL received, the server is stopping"),
	$MHREC(MH$_NOPARAM,	"NOPARAM, the parameter /!AZ is mandatory"),
	$MHREC(MH$_IVPARAM,	"IVPARAM, illegal value !AZ of /!AZ: !AZ"),
	$MHREC(MH$_SYSERR,	"SYSERR, !AZ failed, errno=!SL (!AZ)"),
	$MHREC(MH$_NEWNODE,	"NEWNODE, node !AZ, system ID !UL, adapter !AZ, CC V1.!UL (!UL octets)"),
	$MHREC(MH$_IDCLASH,	"IDCLASH, node !AZ (!AZ) uses the system ID low word !UL of this server"),
	$MHREC(MH$_NAMECLASH,	"NAMECLASH, node !AZ (!AZ, system ID !UL) uses the SCSNODE of this server"),
	$MHREC(MH$_MANYNODES,	"MANYNODES, more than !UL nodes on the LAN, node !AZ is not remembered"),
	$MHREC(MH$_NOTOPIC,	"NOTOPIC, sorry, no documentation on !AZ"),
	$MHREC(MH$_CHOPEN,	"CHOPEN, channel to node !AZ (!UL) is open, CC V1.!UL, pipe quota !UL, buffer !UL, services !XW/!XW"),
	$MHREC(MH$_CHCLOSE,	"CHCLOSE, channel to node !AZ (!UL) is closed: !AZ"),
	$MHREC(MH$_VCOPEN,	"VCOPEN, virtual circuit to node !AZ (!UL) is open: !AZ !AZ on !AZ, datagram !UL, message !UL"),
	$MHREC(MH$_VCCLOSE,	"VCCLOSE, virtual circuit to node !AZ (!UL) is closed: !AZ"),
	$MHREC(MH$_TRSTATS,	"TRSTATS, transport: !UQ packet!%S sent, !UQ retransmitted, !UQ received, !UQ duplicate!%S, !UQ out of order, !UQ of an old channel; window up to !UL"),
	$MHREC(MH$_CONOPEN,	"CONOPEN, connection !AZ of !AZ (!UL) to !AZ is open, credit !SL/!UL"),
	$MHREC(MH$_CONCLOSE,	"CONCLOSE, connection !AZ of !AZ (!UL) is closed: !AZ"),
	$MHREC(MH$_UNITCFG,	"UNITCFG, unit !AZ is !AZ, !UL block!%S!AZ, SLUN !XW"),
	$MHREC(MH$_MSCPERR,	"MSCPERR, end message of !AZ to !AZ of !AZ (!UL) held back: !AZ"),
	$MHREC(MH$_IOERR,	"IOERR, !AZ of unit !AZ, LBN !UL, !UL octets, failed: errno=!SL (!AZ)"),
	$MHREC(MH$_BLKERR,	"BLKERR, !AZ from !AZ (!UL), XCT_ID !XL!XL: !AZ, dropped"),
	$MHREC(MH$_BLKSTATS,	"BLKSTATS, block transfers: !UQ chunk!%S sent (!UQ octets), !UQ RET_CNF, !UQ REQ_DAT, !UQ chunk!%S taken (!UQ octets), !UQ dropped"),
	$MHREC(MH$_MSCPSTATS,	"MSCPSTATS, MSCP server: !UL command!%S in progress, !UQ octets of data buffers in use"),
	$MHREC(MH$_UNITSTATS,	"UNITSTATS, unit !AZ: ONLINE to !UL host!%S, !UL command!%S running, !UL waiting, !UQ read!%S (!UQ octets), !UQ write!%S (!UQ octets)"),
	$MHREC(MH$_BKSTATS,	"BKSTATS, unit !AZ: sector !UL, !UQ read-modify-write!%S needing !UQ sector!%S, !UQ from the cache "
				"(in the last 2/16/128/512 written: !UQ/!UQ/!UQ/!UQ), "
				"!UQ wait!%S for a range, !UQ group fdatasync!%S for !UQ write!%S, !UQ ZERO!%S (!UQ as zeros written)"),
	$MHREC(MH$_IOSTUCK,	"IOSTUCK, !AZ of unit !AZ, LBN !UL, is in the backend for !UL seconds: cancelled"),
	$MHREC(MH$_DEVBUSY,	"DEVBUSY, the device !AZ is in use: mounted on this host, or another server has it"),
	$MHREC(MH$_NODESTATS,	"NODESTATS, node !AZ (!UL): channel !AZ, open !UL time!%S; virtual circuit !AZ, open !UL time!%S; !UL connection!%S open"),
	$MHREC(MH$_ACKSTATS,	"ACKSTATS, acknowledgements (/ACK=!AZ): !UQ asked for at once; !UQ with a packet of ours, !UQ alone: "
				"!UQ asked, !UQ for a duplicate, !UQ for !UL packets, !UQ when drained, !UQ on the tick"),
	$MHREC(MH$_LATSTATS,	"LATSTATS, unit !AZ, !AZ: !UQ command!%S, average !UQ us (backend !UQ, transfers !UQ, the rest !UQ), longest !UQ us; "
				"under 0.1/0.3/1/3/10 ms and longer: !UQ/!UQ/!UQ/!UQ/!UQ/!UQ"),
	$MHREC(MH$_NODIRECT,	"NODIRECT, !AZ: no direct I/O (!AZ), served through the page cache"),
	$MHREC(MH$_NOSTAT,	"NOSTAT, no statistics for MHMON: !AZ failed, errno=!SL (!AZ)"),
	$MHREC(MH$_NOSERVER,	"NOSERVER, no MSCPHUB server runs on this host!AZ"),
	$MHREC(MH$_STATVERS,	"STATVERS, the statistics of !AZ are of version !UL, MHMON reads version !UL"),
	$MHREC(MH$_MANYSERVERS,	"MANYSERVERS, !UL MSCPHUB servers run on this host: give /NODE"),
	$MHREC(MH$_RECORD,	"RECORD, recording every !UL second!%S to !AZ"),
	$MHREC(MH$_MODBUS,	"MODBUS, the counters are served over Modbus/TCP on !AZ, port !UL"),
	$MHREC(MH$_MBUSERR,	"MBUSERR, the counters are not served over Modbus/TCP: !AZ failed, errno=!SL (!AZ)"),
	$MHREC(MH$_JUMBO,	"JUMBO, !AZ has an MTU of !UL!AZ: a packet of a block transfer carries up to !UL octets of data"),
	$MHREC(MH$_SOLICIT,	"SOLICIT, satellite !AZ (!UL) asks for its system disk !AF - !AZ"),
	$MHREC(MH$_SATCFG,	"SATCFG, satellite !AZ is loaded by MOP from unit !AZ, root !AZ, !UL octets a message"),
	$MHREC(MH$_MOPVOL,	"MOPVOL, satellite !AZ (!AZ) asks for its system by MOP !AZ: volunteered, !AZ:[!AZ.SYSCOMMON.SYSEXE]APB.EXE, !UL octets"),
	$MHREC(MH$_MOPLOAD,	"MOPLOAD, satellite !AZ (!AZ) is loaded: !UL octets and its parameters in !UL message!%S, !UL sent again, in !UL ms"),
	$MHREC(MH$_MOPFAIL,	"MOPFAIL, satellite !AZ (!AZ) is not loaded: !AZ"),
	$MHREC(MH$_SATIPCFG,	"SATIPCFG, satellite !AZ is loaded by BOOTP and TFTP as !AZ from unit !AZ, root !AZ"),
	$MHREC(MH$_IPCFG,	"IPCFG, BOOTP and TFTP of the satellites at !AZ/!UL on !AZ, gateway !AZ"),
	$MHREC(MH$_BOOTP,	"BOOTP, satellite !AZ (!AZ) asks by !AZ: given !AZ, boot file !AZ"),
	$MHREC(MH$_TFTPLOAD,	"TFTPLOAD, satellite !AZ (!AZ) has read !UL file!%S, !UQ octets, by TFTP in !UL s; !UL not found"),
	$MHREC(MH$_TFTPFAIL,	"TFTPFAIL, satellite !AZ (!AZ) is not given !AZ: !AZ"),
	$MHREC(MH$_TFTPSTATS,	"TFTPSTATS, satellite !AZ (!AZ): !UL BOOTP answer!%S, !UL file!%S, !UQ octets, !UL not found, !UL refused, !UQ sent again"),
	$MHREC(MH$_MOPSTATS,	"MOPSTATS, satellite !AZ (!AZ): !AZ, loaded !UL time!%S, !UL failure!%S, !UQ message!%S sent, !UQ sent again"),
	$MHREC(MH$_RCVBUF,	"RCVBUF, the socket of !AZ holds !UL octets of frames, not !UL: a burst of jumbo frames can be lost; raise net.core.rmem_max to !UL"),
	$MHREC(MH$_MISALIGN,	"MISALIGN, !AZ starts !SL octets into a physical sector of !UL: every write is a read-modify-write of the disk"),
	$MHREC(MH$_UPTIME,	"UPTIME, MSCPHUB !AZ, node !AZ, up !UL day!%S !2ZL:!2ZL:!2ZL, OpenVMS time of !AZ"),
	$MHREC(MH$_UNSAFE,	"UNSAFE, /SYNC=NONE: a WRITE is answered before its data is on disk - for tests only"),
	$MHREC(MH$_AUTHFAIL,	"AUTHFAIL, node !AZ (!UL, !AZ) sent a CC message with a wrong cluster password, ignored"),
	$MHREC(MH$_STATS,	"STATS, rx !UQ frame!%S (!UQ CC, !UQ TR, !UQ dropped, !UQ own, !UQ bad password), tx !UQ frame!%S, !UQ error!%S")
	};

static	EMSG_RECORD_DESC	s_msgdsc = {
	.msgnr		= (unsigned) $ARRSZ(s_msgtab),
	.facno		= MH$K_FACNO,
	.msgrec		= s_msgtab,
	.facname	= __FAC__
	};

/*
**  OpenVMS time of the UNIX epoch: 40587 days from 17-NOV-1858, in 100 ns
*/
#define	MH$K_VMS_EPOCH		35067168000000000ULL

static	const char	s_hexdigits [] = "0123456789ABCDEF";

/*
**  The zone of the OpenVMS time, /TIMEZONE
*/
enum	{
	MH$K_TZ_LOCAL	= 0,			/* The zone of the host, summer time and all	*/
	MH$K_TZ_FIXED				/* UTC + S_TZOFF				*/
	};

static	int		s_tzmode = MH$K_TZ_LOCAL;
static	int		s_tzoff;		/* Seconds east of Greenwich			*/



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Register the message catalogue of the facility.  Called first: the
**	diagnostics of the command line are signalled through it.
**
**  FORMAL PARAMETERS:
**	None.
**
**  IMPLICIT INPUTS/OUTPUTS:
**	S_MSGTAB, S_MSGDSC; the message output goes to the standard error
**	until /LOGFILE redirects it.
**
**  RETURN VALUE:
**	The condition value of UTIL$INIMSG.
**--
*/
int	mh$inimsg	(void)
{
	__util$setlogfd(STDERR_FILENO);

	return	(int) __util$inimsg(&s_msgdsc);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Convert a UNIX time to the OpenVMS 64-bit binary time: 100 ns units
**	since 17-NOV-1858 00:00.  The SWINCARN and CURTIME of PPD START and the
**	TRANSMIT_TIME of a CC message are in this form; SWINCARN must be a
**	real one - 0 or UNIX seconds make the server "older" than any VMS boot,
**	which a VMS node with a clashing identity answers by CLUEXIT.
**
**  FORMAL PARAMETERS:
**
**	a_sec		Seconds of the UNIX epoch
**	a_nsec		Nanoseconds
**	a_vmstime	Output: the OpenVMS time
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - the time precedes 17-NOV-1858.
**--
*/
int	mh$unix2vms	(
		int64_t		a_sec,
		int64_t		a_nsec,
		uint64_t *	a_vmstime
			)
{
int64_t	l_ticks;

	l_ticks = a_sec * 10000000LL + a_nsec / 100;

	if ( (l_ticks < 0) && ((uint64_t) (-l_ticks) > MH$K_VMS_EPOCH) )
		return	STS$K_ERROR;

	*a_vmstime = (uint64_t) ((int64_t) MH$K_VMS_EPOCH + l_ticks);

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Take the zone the OpenVMS time of the server is in.  An OpenVMS node
**	keeps local time, not UTC; the SWINCARN of PPD START and the CURTIME
**	of the SB are shown by SCACP and SHOW CLUSTER as that node's own.
**	Only their order matters to the protocol, so
**	the zone is for the eyes of the operator.
**
**  FORMAL PARAMETERS:
**
**	a_spec		LOCAL - the zone of the host (TZ, /etc/localtime), with
**			its summer time; UTC; [+|-]hh[:mm] - a fixed offset
**			east of Greenwich, up to 14 hours.  NULL or "" - LOCAL.
**
**  IMPLICIT OUTPUTS:
**	S_TZMODE, S_TZOFF.
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - not one of the forms.
**--
*/
int	mh$tz_set	(
	const	char *		a_spec
			)
{
size_t	l_pos = 0, l_pos2 = 0, l_len;
int	l_sign = 1, l_hh, l_mm = 0;
uint8_t	l_h8 = 0, l_m8 = 0;

	if ( !a_spec || !*a_spec || !strcasecmp(a_spec, "LOCAL") )
		{
		s_tzmode = MH$K_TZ_LOCAL;
		return	STS$K_SUCCESS;
		}

	s_tzmode = MH$K_TZ_FIXED;
	s_tzoff = 0;

	if ( !strcasecmp(a_spec, "UTC") )
		return	STS$K_SUCCESS;

	if ( (*a_spec == '+') || (*a_spec == '-') )
		l_sign = (*a_spec++ == '-') ? -1 : 1;

	l_len = strlen(a_spec);

	/*
	**  The hour is one or two digits: the scanner takes any run of digits, so more than two
	**  (leading zeros included) is told by where it stopped.  The limit is 14, as the zone is
	**  checked below with the minutes.  A ':' and exactly two digits of minutes may follow.
	*/
	if ( !(1 & $SCAN_FAO("!UB{0,14}!+", a_spec, l_len, &l_pos, $U8(&l_h8))) || (l_pos > 2) )
		return	STS$K_ERROR;

	l_hh = l_h8;

	if ( l_pos < l_len )
		{
		if ( !(1 & $SCAN_FAO(":!2UB{0,59}", a_spec + l_pos, l_len - l_pos, &l_pos2, $U8(&l_m8))) )
			return	STS$K_ERROR;

		l_mm = l_m8;
		}

	if ( l_hh * 60 + l_mm > 14 * 60 )
		return	STS$K_ERROR;

	s_tzoff = l_sign * (l_hh * 3600 + l_mm * 60);

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The zone of /TIMEZONE as text: "UTC+03:00", "the host, UTC+03:00".
**
**  FORMAL PARAMETERS:
**
**	a_buf		Output: the text, ASCIZ
**	a_bufsz		Its size, 32 is enough
**
**  RETURN VALUE:
**	STS$K_SUCCESS.
**--
*/
int	mh$tz_name	(
		char *		a_buf,
		unsigned	a_bufsz
			)
{
time_t		l_now = time(NULL);
struct tm	l_tm;
long		l_off = s_tzoff;

	if ( (s_tzmode == MH$K_TZ_LOCAL) && localtime_r(&l_now, &l_tm) )
		l_off = l_tm.tm_gmtoff;

	snprintf(a_buf, a_bufsz, "%sUTC%c%02ld:%02ld", (s_tzmode == MH$K_TZ_LOCAL) ? "the host, " : "",
		(l_off < 0) ? '-' : '+', labs(l_off) / 3600, (labs(l_off) / 60) % 60);

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The current OpenVMS time, from the real-time clock, in the zone of
**	/TIMEZONE.
**
**  FORMAL PARAMETERS:
**
**	a_vmstime	Output: the OpenVMS time
**
**  IMPLICIT INPUTS:
**	S_TZMODE, S_TZOFF.
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - CLOCK_GETTIME failed, ERRNO is set.
**--
*/
int	mh$vmstime	(
		uint64_t *	a_vmstime
			)
{
struct timespec	l_ts;
struct tm	l_tm;
int64_t		l_off = s_tzoff;

	if ( clock_gettime(CLOCK_REALTIME, &l_ts) )
		return	$LOG_FAO(STS$K_ERROR, "clock_gettime(CLOCK_REALTIME) failed, errno=!SL", errno);

	if ( (s_tzmode == MH$K_TZ_LOCAL) && localtime_r(&l_ts.tv_sec, &l_tm) )
		l_off = l_tm.tm_gmtoff;

	return	mh$unix2vms((int64_t) l_ts.tv_sec + l_off, (int64_t) l_ts.tv_nsec, a_vmstime);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Convert a string of hexadecimal digits to octets, the first pair of
**	digits giving the first octet.  The string must fill the area exactly.
**
**  FORMAL PARAMETERS:
**
**	a_hex		The digits
**	a_hexlen	Their number
**	a_bin		Output area
**	a_binsz		Its size: a_hexlen must be twice that; up to
**			SCAN$K_MAXRPT (256) octets
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - wrong length or a character that is
**	not a hexadecimal digit; A_BIN is not changed then.
**--
*/
int	mh$hex2bin	(
	const	char *		a_hex,
		unsigned	a_hexlen,
		uint8_t *	a_bin,
		unsigned	a_binsz
			)
{
	/*
	**  "!2XB[#]": a_binsz pairs of digits, either case, no "0x", nothing
	**  after them; an [n] of the scanner is 1 ... SCAN$K_MAXRPT octets
	*/
	if ( a_hexlen != 2 * a_binsz )
		return	STS$K_ERROR;

	if ( !a_binsz )
		return	STS$K_SUCCESS;

	if ( a_binsz > SCAN$K_MAXRPT )
		return	STS$K_ERROR;

	/*
	**  Into a local area first: the scanner may store some octets before it
	**  meets a bad digit, and A_BIN must not change then.  The area is
	**  cleared on either way out: /AUTHORIZE is the password hash of the
	**  cluster, and its caller clears its own copy (MSCPHUB) - one left on
	**  the stack here would undo that
	*/
	{
	uint8_t	l_bin [SCAN$K_MAXRPT];
	int	l_ok;

	if ( (l_ok = 1 & $SCAN_FAO("!2XB[#]", a_hex, a_hexlen, NULL, a_binsz, $U8(l_bin))) )
		memcpy(a_bin, l_bin, a_binsz);

	explicit_bzero(l_bin, a_binsz);

	return	l_ok ? STS$K_SUCCESS : STS$K_ERROR;
	}
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Take a time of day, hh:mm or hh:mm:ss (/ENDING of MHMON): the fields
**	are whole decimal numbers, hh 0 - 23, mm and ss 0 - 59, nothing
**	before or after them.
**
**  FORMAL PARAMETERS:
**
**	a_txt		The text, no terminating zero needed
**	a_len		Its length
**	a_hh, a_mm, a_ss Output: the hour, the minute, the second (0 when
**			the text has none)
**	a_pos		Output: where the scan stopped (the column is it + 1);
**			may be NULL
**
**  RETURN VALUE:
**	STS$K_SUCCESS; a FAO$K_* condition value of $SCAN_FAO - not a time.
**--
*/
int	mh$hms	(
	const	char *		a_txt,
		size_t		a_len,
		uint8_t *	a_hh,
		uint8_t *	a_mm,
		uint8_t *	a_ss,
		size_t *	a_pos
			)
{
size_t	l_pos = 0, l_pos2 = 0;
uint8_t	l_hh = 0, l_mm = 0, l_ss = 0;
int	l_sts;

	/*
	**  No optional groups in the scanner: hh:mm, then the rest, if any,
	**  must be :ss
	*/
	if ( (1 & (l_sts = $SCAN_FAO("!UB{0,23}:!UB{0,59}!+", a_txt, a_len, &l_pos, $U8(&l_hh), $U8(&l_mm)))) && (l_pos < a_len) )
		{
		l_sts = $SCAN_FAO(":!UB{0,59}", a_txt + l_pos, a_len - l_pos, &l_pos2, $U8(&l_ss));
		l_pos += l_pos2;
		}

	if ( a_pos )
		*a_pos = l_pos;

	if ( !(1 & l_sts) )
		return	l_sts;

	*a_hh = l_hh;
	*a_mm = l_mm;
	*a_ss = l_ss;

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Tell the log where $SCAN_FAO refused a text, before the caller
**	signals what it expected (MH$_IVPARAM): the column and the status.
**
**  FORMAL PARAMETERS:
**
**	a_what		The parameter, e.g. "UNIT0" (no slash), ASCIZ
**	a_txt		The text, ASCIZ
**	a_pos		Where the scan stopped, 0-based
**	a_sts		The condition value of $SCAN_FAO
**
**  RETURN VALUE:
**	A_STS.
**--
*/
int	mh$scanerr	(
	const	char *		a_what,
	const	char *		a_txt,
		size_t		a_pos,
		int		a_sts
			)
{
	$LOG_FAO(STS$K_ERROR, "/!AZ \"!AZ\" refused at column !UL, status !XL", a_what, a_txt, (unsigned) a_pos + 1, a_sts);

	return	a_sts;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Format a MAC address the DEC way, XX-XX-XX-XX-XX-XX.
**
**  FORMAL PARAMETERS:
**
**	a_mac		The six octets
**	a_out		Output area, ASCIZ
**	a_outsz		Its size, at least 18
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - the area is too small.
**--
*/
int	mh$mac2str	(
	const	uint8_t *	a_mac,
		char *		a_out,
		unsigned	a_outsz
			)
{
char *		l_p = a_out;

	if ( a_outsz < 3 * NISCA$K_SZ_MAC )
		return	STS$K_ERROR;

	for ( int i = 0; i < NISCA$K_SZ_MAC; i++ )
		{
		*l_p++ = s_hexdigits[a_mac[i] >> 4];
		*l_p++ = s_hexdigits[a_mac[i] & 0x0F];
		*l_p++ = (i < NISCA$K_SZ_MAC - 1) ? '-' : '\0';
		}

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The time to measure intervals by: nanoseconds of CLOCK_MONOTONIC.
**
**  FORMAL PARAMETERS:
**	None.
**
**  RETURN VALUE:
**	The nanoseconds.
**--
*/
uint64_t mh$now_ns	(void)
{
struct timespec	l_ts;

	clock_gettime(CLOCK_MONOTONIC, &l_ts);

	return	((uint64_t) l_ts.tv_sec * 1000000000ULL) + (uint64_t) l_ts.tv_nsec;
}
