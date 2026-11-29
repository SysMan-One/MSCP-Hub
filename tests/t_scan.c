#define	__MODULE__	"T_SCAN"
#define	__IDENT__	"X.01-25ECO04"
#define	__REV__		"1.25.4"

/*
**++
**
**  FACILITY:	MSCPHUB - MSCP disk server for OpenVMS nodes, over NISCA
**
**  MODULE:	t_scan.c
**
**  ABSTRACT:	The parsers of the texts moved to the $SCAN_FAO of StarLet
**		1.9.1, each against a verbatim copy of the code it replaced:
**
**		    mh$hex2bin		/AUTHORIZE, the MAC of /SATELLITEn (MHUTL)
**		    mh$hms		/ENDING of MHMON (was sscanf, MHMON)
**		    mh$mop_mac		the MAC of /SATELLITEn (MHMOP)
**		    mh$mop_ip		IP= of /SATELLITEn (was sscanf)
**		    mh$mop_size		SIZE= of /SATELLITEn (was strtol)
**		    mh$mscp_name	the name DKcnnnn of /UNITn (was atoi, MHMSCP)
**		    mh$mscp_media	MEDIA= of /UNITn (was atoi)
**		    mh$mscp_sector	SECTOR= of /UNITn (was atoi)
**		    mh$tftp_ipaddr	/IPADDRESS, /GATEWAY (was strtoul, MHTFTP)
**		    mh$tftp_optval	the value of an option of a TFTP RRQ (was strtoul)
**		    mh$mbus_port	the port of /MODBUS (was strtoul, MHMBUS)
**
**		For each: a corpus of legitimate texts - the old and the new
**		code must take every one and give the same values; a corpus of
**		hostile texts - the new code must refuse every one, and the
**		cases the old code took are listed (the intended changes); and
**		a random corpus over the alphabet of the field, where the new
**		code must never take what the old one refused, nor give another
**		value.  The new code is given each text in a heap area of its
**		exact length, with no terminating zero, so that AddressSanitizer
**		sees a read past it; a refused text must leave the outputs alone.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**		29-NOV-2026	RRL	X.01-25ECO04 : Initial version.
**
**--
*/

#include	<stdarg.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<strings.h>

#include	"mh_def.h"

static	int	s_fails, s_checks, s_changed, s_nlegit, s_nhostile;

#define	$CHECK(cond, ...)	s_t$check((cond), __LINE__, __VA_ARGS__)

static	void	s_t$check	(
		int		a_ok,
		int		a_line,
	const	char *		a_fmt,
			...
			)
{
va_list	l_ap;

	s_checks++;

	if ( a_ok )
		return;

	s_fails++;
	fprintf(stderr, "T_SCAN:%d: FAILED: ", a_line);
	va_start(l_ap, a_fmt);
	vfprintf(stderr, a_fmt, l_ap);
	va_end(l_ap);
	fputc('\n', stderr);
}

/*
**  A text with its length: an embedded NUL is written "\0" in a literal,
**  and the length is then given; 0 - strlen().
*/
typedef struct t_txt_t {
	const char	*s;
	size_t		len;
} T$TXT;

#define	$T(s)		{ (s), 0 }
#define	$TL(s)		{ (s), sizeof(s) - 1 }

static	size_t	s_t$len	(const T$TXT *a_t)	{ return a_t->len ? a_t->len : strlen(a_t->s); }

/*
**  A copy of a text in a heap area of its exact length, no terminating zero.
*/
static	char *	s_t$dup	(
	const	char *		a_s,
		size_t		a_len
			)
{
char	*l_p = malloc(a_len ? a_len : 1);

	if ( !l_p )
		abort();

	memcpy(l_p, a_s, a_len);

	return	l_p;
}

/*
**  A printable form of a text, for the messages
*/
static	const char *	s_t$show	(
	const	char *		a_s,
		size_t		a_len
			)
{
static	char	l_buf [8][256];
static	int	l_i;
char		*l_o = l_buf[l_i = (l_i + 1) % 8];
size_t		l_n = 0;

	for ( size_t i = 0; (i < a_len) && (l_n < sizeof(l_buf[0]) - 8); i++ )
		{
		unsigned char l_c = (unsigned char) a_s[i];

		if ( (l_c >= 0x20) && (l_c < 0x7F) && (l_c != '\\') )
			l_o[l_n++] = (char) l_c;
		else	l_n += (size_t) snprintf(l_o + l_n, 8, "\\x%02X", l_c);
		}

	l_o[l_n] = '\0';

	return	l_o;
}

static	unsigned	s_rnd = 12345;

static	unsigned	s_t$rnd	(void)
{
	s_rnd = s_rnd * 1103515245U + 12345U;

	return	(s_rnd >> 8) & 0xFFFFFF;
}

/*
**  A random text of up to a_max characters of the alphabet, or of any byte
**  (1 time in 16)
*/
static	size_t	s_t$fuzz	(
		char *		a_buf,
		size_t		a_max,
	const	char *		a_alpha
			)
{
size_t	l_len = s_t$rnd() % (a_max + 1), l_na = strlen(a_alpha);

	for ( size_t i = 0; i < l_len; i++ )
		a_buf[i] = (s_t$rnd() % 16) ? a_alpha[s_t$rnd() % l_na] : (char) (1 + s_t$rnd() % 255);

	a_buf[l_len] = '\0';

	return	l_len;
}

#define	T$K_NFUZZ	200000



/*
**  ======================================================================
**  The old code, copied verbatim from the revisions before StarLet 1.9.1
**  (only the names are prefixed old_, and the statements around a parse
**  are made a routine that returns what the parse took)
**  ======================================================================
*/

/* mh_utl.c X.01-25 */
static	int	s_mh$xdigit	(
		char		a_chr,
		unsigned *	a_val
			)
{
	if ( (a_chr >= '0') && (a_chr <= '9') )
		*a_val = (unsigned) (a_chr - '0');
	else if ( (a_chr >= 'A') && (a_chr <= 'F') )
		*a_val = (unsigned) (a_chr - 'A' + 10);
	else if ( (a_chr >= 'a') && (a_chr <= 'f') )
		*a_val = (unsigned) (a_chr - 'a' + 10);
	else	return	STS$K_ERROR;

	return	STS$K_SUCCESS;
}

static	int	old_hex2bin	(
	const	char *		a_hex,
		unsigned	a_hexlen,
		uint8_t *	a_bin,
		unsigned	a_binsz
			)
{
unsigned	l_hi, l_lo;

	if ( a_hexlen != 2 * a_binsz )
		return	STS$K_ERROR;

	for ( unsigned i = 0; i < a_binsz; i++ )
		{
		if ( !(1 & s_mh$xdigit(a_hex[2 * i], &l_hi)) || !(1 & s_mh$xdigit(a_hex[2 * i + 1], &l_lo)) )
			return	STS$K_ERROR;

		a_bin[i] = (uint8_t) ((l_hi << 4) | l_lo);
		}

	return	STS$K_SUCCESS;
}

/* mh_mop.c X.01-25ECO01 */
static	int	old_mop_mac	(
	const	char *		a_str,
		unsigned	a_len,
		uint8_t *	a_mac
			)
{
char	l_hex [2 * NISCA$K_SZ_MAC];

	if ( a_len != 3 * NISCA$K_SZ_MAC - 1 )
		return	STS$K_ERROR;

	for ( unsigned i = 0; i < NISCA$K_SZ_MAC; i++ )
		{
		if ( (i < NISCA$K_SZ_MAC - 1) && (a_str[3 * i + 2] != '-') && (a_str[3 * i + 2] != ':') )
			return	STS$K_ERROR;

		l_hex[2 * i]	 = a_str[3 * i];
		l_hex[2 * i + 1] = a_str[3 * i + 1];
		}

	return	old_hex2bin(l_hex, sizeof(l_hex), a_mac, NISCA$K_SZ_MAC);
}

static	int	old_mop_ip	(
	const	char *		a_str,
		uint32_t *	a_ip
			)
{
unsigned	l_b [4];
char		l_c;

	if ( (strspn(a_str, "0123456789.") != strlen(a_str)) || (4 != sscanf(a_str, "%3u.%3u.%3u.%3u%c", &l_b[0], &l_b[1], &l_b[2], &l_b[3], &l_c))
		|| (a_str[0] == '.') )
		return	STS$K_ERROR;

	for ( unsigned i = 0; i < 4; i++ )
		if ( l_b[i] > 255 )
			return	STS$K_ERROR;

	*a_ip = (l_b[0] << 24) | (l_b[1] << 16) | (l_b[2] << 8) | l_b[3];

	return	*a_ip ? STS$K_SUCCESS : STS$K_ERROR;
}

/* mh_mop.c X.01-25ECO01, mh$mop_init(): l_f[3] of /SATELLITEn */
static	int	old_mop_size	(
		char *		a_f3,
		unsigned *	a_size
			)
{
char	*l_p;
long	l_size;

	if ( strncasecmp(a_f3, "SIZE=", 5) || ((l_size = strtol(a_f3 + 5, &l_p, 10)), *l_p)
		|| (l_size < MH$K_MOP_MINSIZE) || (l_size > MH$K_MOP_DEFSIZE) )
		return	STS$K_ERROR;

	*a_size = (unsigned) l_size;

	return	STS$K_SUCCESS;
}

/* mh_mscp.c X01-22, mh$mscp_init(): the name of /UNITn */
static	int	old_mscp_name	(
		char *		l_spec,
		unsigned *	a_num
			)
{
unsigned	l_num;

	if ( (strlen(l_spec) < 4) || (strlen(l_spec) > 7) || memcmp(l_spec, "DK", 2) || (l_spec[2] < 'A') || (l_spec[2] > 'Z')
		|| (strspn(l_spec + 3, "0123456789") != strlen(l_spec + 3)) || ((l_num = (unsigned) atoi(l_spec + 3)) > 9999) )
		return	STS$K_ERROR;

	*a_num = l_num;

	return	STS$K_SUCCESS;
}

/* mh_mscp.c X01-22 */
static	int	old_mscp_media	(
	const	char *		a_unit,
	const	char *		a_media,
		uint32_t *	a_id
			)
{
unsigned	l_nlet, l_num, l_ndig;
uint32_t	l_id;

	for ( l_nlet = 0; (a_media[l_nlet] >= 'A') && (a_media[l_nlet] <= 'Z'); l_nlet++ )
		;

	l_ndig = (unsigned) strspn(a_media + l_nlet, "0123456789");

	if ( (l_nlet < 2) || (l_nlet > 3) || !l_ndig || (l_ndig > 3) || a_media[l_nlet + l_ndig] || ((l_num = (unsigned) atoi(a_media + l_nlet)) > 127) )
		return	STS$K_ERROR;

	l_id = ((uint32_t) (a_unit[0] - '@') << 27) | ((uint32_t) (a_unit[1] - '@') << 22) | ((uint32_t) (a_media[0] - '@') << 17)
		| ((uint32_t) (a_media[1] - '@') << 12) | l_num;

	if ( l_nlet == 3 )
		l_id |= (uint32_t) (a_media[2] - '@') << 7;

	*a_id = l_id;

	return	STS$K_SUCCESS;
}

/*
**  mh_mscp.c X01-22, mh$mscp_init(): SECTOR= - taken in the loop of the
**  options, checked after it; 0 meant no SECTOR.  a_opt is the option,
**  "SECTOR=..."
*/
static	int	old_mscp_sector	(
		char *		l_opt,
		unsigned *	a_ssz
			)
{
unsigned	l_ssz = 0;

	if ( !strncmp(l_opt, "SECTOR=", 7) && (strspn(l_opt + 7, "0123456789") == strlen(l_opt + 7)) && l_opt[7] )
		l_ssz = (unsigned) atoi(l_opt + 7);
	else	return	STS$K_ERROR;

	if ( l_ssz && ((l_ssz < 512) || (l_ssz > 4096) || (l_ssz & (l_ssz - 1))) )
		return	STS$K_ERROR;

	*a_ssz = l_ssz;

	return	STS$K_SUCCESS;
}

/* mh_tftp.c X.01-25ECO01 */
static	int	old_ip_addr	(
	const	char *		a_str,
		uint32_t *	a_addr,
		int *		a_plen
			)
{
const	char	*l_p = a_str;
char		*l_end;
unsigned long	l_v;
uint32_t	l_a = 0;

	for ( int i = 0; i < 4; i++ )
		{
		if ( (*l_p < '0') || (*l_p > '9') )
			return	STS$K_ERROR;

		l_v = strtoul(l_p, &l_end, 10);

		if ( (l_v > 255) || (l_end - l_p > 3) || ((i < 3) && (*l_end != '.')) )
			return	STS$K_ERROR;

		l_a = (l_a << 8) | (uint32_t) l_v;
		l_p = l_end + (i < 3);
		}

	if ( a_plen )
		*a_plen = -1;

	if ( *l_p == '/' )
		{
		if ( !a_plen || (l_p[1] < '0') || (l_p[1] > '9') || ((l_v = strtoul(l_p + 1, &l_end, 10)), *l_end) || (l_v < 8) || (l_v > 30) )
			return	STS$K_ERROR;

		*a_plen = (int) l_v;
		}
	else if ( *l_p )
		return	STS$K_ERROR;

	*a_addr = l_a;

	return	STS$K_SUCCESS;
}

/* mh_tftp.c X.01-25ECO01, s_mh$tftp_rrq(): the value of an option */
static	int	old_optval	(
	const	char *		a_val,
		uint64_t *	a_v
			)
{
unsigned long	l_v;
char		*l_end;

	l_v = strtoul(a_val, &l_end, 10);

	if ( *l_end || !*a_val )
		return	STS$K_ERROR;

	*a_v = l_v;

	return	STS$K_SUCCESS;
}

/*
**  mh_mbus.c X.01-24ECO03, mh$mbus_start(): the port.  The copy into
**  l_port [8] is not done here - it ran past the area for a port of 8 or
**  more characters ("00000000502"); *a_overrun says so.
*/
static	int	old_mbus_port	(
	const	char *		l_colon,
		uint16_t *	a_port,
		int *		a_overrun
			)
{
unsigned long	l_num;
char		*l_end;

	l_num = strtoul(l_colon, &l_end, 10);

	if ( *l_end || !l_num || (l_num > 65535) )
		return	STS$K_ERROR;

	*a_overrun = ((size_t) (l_end - l_colon) >= 8);
	*a_port = (uint16_t) l_num;

	return	STS$K_SUCCESS;
}

/* mhmon.c X01-21, s_mhmon$check(): /ENDING */
static	int	old_hms	(
	const	char *		a_ending,
		unsigned *	a_h,
		unsigned *	a_m,
		unsigned *	a_s
			)
{
unsigned	l_h = 0, l_m = 0, l_s = 0;
int		l_n;

	l_n = sscanf(a_ending, "%u:%u:%u", &l_h, &l_m, &l_s);

	if ( (l_n < 2) || (l_h > 23) || (l_m > 59) || (l_s > 59) )
		return	STS$K_ERROR;

	*a_h = l_h;
	*a_m = l_m;
	*a_s = l_s;

	return	STS$K_SUCCESS;
}



/*
**  ======================================================================
**  One site: the old and the new code made alike - a text in, a status
**  and a value (up to 16 octets) out
**  ======================================================================
*/
typedef struct t_site_t {
	const char	*name;
	int		(*old) (const char *a_asciz, uint8_t *a_val);			/* a_asciz - zero terminated	*/
	int		(*new) (const char *a_txt, size_t a_len, uint8_t *a_val);	/* a_txt - exact length		*/
	unsigned	vlen;								/* Octets of the value		*/
	const char	*alpha;								/* The alphabet of the fuzz	*/
	size_t		fmax;								/* The longest fuzzed text	*/
} T$SITE;

/* hex2bin of 8 octets: /AUTHORIZE */
static int o_hex8 (const char *a, uint8_t *v) { return old_hex2bin(a, (unsigned) strlen(a), v, 8); }
static int n_hex8 (const char *a, size_t l, uint8_t *v) { return mh$hex2bin(a, (unsigned) l, v, 8); }

static int o_mac (const char *a, uint8_t *v) { return old_mop_mac(a, (unsigned) strlen(a), v); }
static int n_mac (const char *a, size_t l, uint8_t *v) { return mh$mop_mac(a, l, v, NULL); }

static int o_ip (const char *a, uint8_t *v) { return old_mop_ip(a, (uint32_t *) v); }
static int n_ip (const char *a, size_t l, uint8_t *v) { return mh$mop_ip(a, l, (uint32_t *) v, NULL); }

static int o_size (const char *a, uint8_t *v) { char b [512]; snprintf(b, sizeof(b), "%s", a); return old_mop_size(b, (unsigned *) v); }
static int n_size (const char *a, size_t l, uint8_t *v) { return mh$mop_size(a, l, (unsigned *) v, NULL); }

static int o_name (const char *a, uint8_t *v) { char b [512]; snprintf(b, sizeof(b), "%s", a); return old_mscp_name(b, (unsigned *) v); }
static int n_name (const char *a, size_t l, uint8_t *v) { return mh$mscp_name(a, l, (unsigned *) v, NULL); }

static int o_media (const char *a, uint8_t *v) { return old_mscp_media("DKA100", a, (uint32_t *) v); }
static int n_media (const char *a, size_t l, uint8_t *v) { return mh$mscp_media("DKA100", a, l, (uint32_t *) v, NULL); }

/* SECTOR=: the old code is given the whole option, the new one its value */
static int o_sector (const char *a, uint8_t *v) { char b [512]; snprintf(b, sizeof(b), "SECTOR=%s", a); return old_mscp_sector(b, (unsigned *) v); }
static int n_sector (const char *a, size_t l, uint8_t *v) { return mh$mscp_sector(a, l, (unsigned *) v, NULL); }

/* /IPADDRESS: the address and the prefix length, 8 octets */
static int o_ipp (const char *a, uint8_t *v) { return old_ip_addr(a, (uint32_t *) v, (int *) (v + 4)); }
static int n_ipp (const char *a, size_t l, uint8_t *v) { return mh$tftp_ipaddr(a, l, (uint32_t *) v, (int *) (v + 4), NULL); }

/* /GATEWAY: no prefix may be */
static int o_gw (const char *a, uint8_t *v) { return old_ip_addr(a, (uint32_t *) v, NULL); }
static int n_gw (const char *a, size_t l, uint8_t *v) { return mh$tftp_ipaddr(a, l, (uint32_t *) v, NULL, NULL); }

static int o_opt (const char *a, uint8_t *v) { return old_optval(a, (uint64_t *) v); }
static int n_opt (const char *a, size_t l, uint8_t *v) { return mh$tftp_optval(a, l, (uint64_t *) v, NULL); }

static int o_port (const char *a, uint8_t *v) { int x; return old_mbus_port(a, (uint16_t *) v, &x); }
static int n_port (const char *a, size_t l, uint8_t *v) { return mh$mbus_port(a, l, (uint16_t *) v, NULL); }

/* /ENDING: the old values are unsigned, the new ones octets: both as 3 octets */
static int o_hms (const char *a, uint8_t *v)
{
unsigned h, m, s;
int st = old_hms(a, &h, &m, &s);

	if ( 1 & st )
		{
		v[0] = (uint8_t) h;
		v[1] = (uint8_t) m;
		v[2] = (uint8_t) s;
		}

	return	st;
}
static int n_hms (const char *a, size_t l, uint8_t *v) { return mh$hms(a, l, v, v + 1, v + 2, NULL); }

static	const T$SITE	s_sites [] = {
	{ "hex2bin",	o_hex8,		n_hex8,		8,	"0123456789abcdefABCDEFgx -+",	18 },
	{ "mop_mac",	o_mac,		n_mac,		6,	"0123456789abcdefABCDEF-:. x",	19 },
	{ "mop_ip",	o_ip,		n_ip,		4,	"0123456789. +-x/",		20 },
	{ "mop_size",	o_size,		n_size,		4,	"SIZEsize=0123456789 +-x\t",	14 },
	{ "mscp_name",	o_name,		n_name,		4,	"DKAZdka0123456789 +-x",	9 },
	{ "mscp_media",	o_media,	n_media,	4,	"RZDAFrz0123456789 +-",		7 },
	{ "mscp_sector",o_sector,	n_sector,	4,	"0123456789 +-x\t",		12 },
	{ "ipaddress",	o_ipp,		n_ipp,		8,	"0123456789./ +-x",		22 },
	{ "gateway",	o_gw,		n_gw,		4,	"0123456789./ +-x",		20 },
	{ "tftp_optval",o_opt,		n_opt,		8,	"0123456789 +-x\t",		24 },
	{ "mbus_port",	o_port,		n_port,		2,	"0123456789 +-x\t",		24 },
	{ "hms",	o_hms,		n_hms,		3,	"0123456789: +-x\t",		12 }
	};

enum	{ T$K_HEX8 = 0, T$K_MAC, T$K_IP, T$K_SIZE, T$K_NAME, T$K_MEDIA, T$K_SECTOR, T$K_IPP, T$K_GW, T$K_OPT, T$K_PORT, T$K_HMS };



/*
**  Run one text through both: a_legit - both must take it, the same value;
**  otherwise the new code must refuse it.  Returns 1 if the old code took
**  a text the new one refuses.
*/
static	int	s_t$one	(
	const	T$SITE *	a_site,
	const	char *		a_s,
		size_t		a_len,
		int		a_legit
			)
{
uint8_t	l_ov [16], l_nv [16], l_sentinel [16];
char	*l_dup = s_t$dup(a_s, a_len), l_z [512];
int	l_osts, l_nsts;

	memset(l_ov, 0xA5, sizeof(l_ov));
	memset(l_nv, 0xA5, sizeof(l_nv));
	memset(l_sentinel, 0xA5, sizeof(l_sentinel));

	/*
	**  The old code reads up to the zero: an embedded one cuts the text
	*/
	memcpy(l_z, a_s, (a_len < sizeof(l_z) - 1) ? a_len : sizeof(l_z) - 1);
	l_z[(a_len < sizeof(l_z) - 1) ? a_len : sizeof(l_z) - 1] = '\0';

	l_osts = a_site->old(l_z, l_ov);
	l_nsts = a_site->new(l_dup, a_len, l_nv);
	free(l_dup);

	/*
	**  /IPADDRESS of no prefix: the old code left the prefix -1 also when it refused; the
	**  value compared is the one of a success only
	*/
	if ( a_legit )
		{
		$CHECK((1 & l_osts) && (1 & l_nsts) && !memcmp(l_ov, l_nv, a_site->vlen),
			"%s \"%s\": legitimate, old %s, new %s (status %X)%s", a_site->name, s_t$show(a_s, a_len),
			(1 & l_osts) ? "takes" : "refuses", (1 & l_nsts) ? "takes" : "refuses", l_nsts,
			((1 & l_osts) && (1 & l_nsts)) ? ", values differ" : "");
		return	0;
		}

	if ( 1 & l_nsts )
		{
		/*
		**  Random corpus: the new code may take a text only as the old one does
		*/
		$CHECK((1 & l_osts) && !memcmp(l_ov, l_nv, a_site->vlen), "%s \"%s\": the new code takes what the old %s",
			a_site->name, s_t$show(a_s, a_len), (1 & l_osts) ? "gives another value of" : "refuses");
		return	0;
		}

	$CHECK(!memcmp(l_nv, l_sentinel, a_site->vlen), "%s \"%s\": refused, but the output is changed", a_site->name, s_t$show(a_s, a_len));

	return	(1 & l_osts) ? 1 : 0;
}

/*
**  A hostile text: the new code must refuse it; the old code taking it is
**  an intended change, listed
*/
static	void	s_t$hostile	(
		unsigned	a_site,
	const	T$TXT *		a_t,
		unsigned	a_n
			)
{
	for ( unsigned i = 0; i < a_n; i++, s_nhostile++ )
		{
		size_t	l_len = s_t$len(&a_t[i]);
		uint8_t	l_nv [16];
		char	*l_dup = s_t$dup(a_t[i].s, l_len);
		int	l_nsts = s_sites[a_site].new(l_dup, l_len, l_nv);

		free(l_dup);
		$CHECK(!(1 & l_nsts), "%s \"%s\": hostile, the new code takes it", s_sites[a_site].name, s_t$show(a_t[i].s, l_len));

		if ( s_t$one(&s_sites[a_site], a_t[i].s, l_len, 0) )
			{
			s_changed++;
			printf("  %-12s \"%s\": the old code took it, refused now\n", s_sites[a_site].name, s_t$show(a_t[i].s, l_len));
			}
		}
}

static	void	s_t$legit	(
		unsigned	a_site,
	const	T$TXT *		a_t,
		unsigned	a_n
			)
{
	for ( unsigned i = 0; i < a_n; i++, s_nlegit++ )
		s_t$one(&s_sites[a_site], a_t[i].s, s_t$len(&a_t[i]), 1);
}

static	void	s_t$fuzzsite	(
		unsigned	a_site,
	const	T$TXT *		a_ok,
		unsigned	a_nok
			)
{
char		l_buf [64];
unsigned	l_changed = 0, l_mchanged = 0, l_nmut = 0;
size_t		l_len;

	for ( unsigned i = 0; i < T$K_NFUZZ; i++ )
		{
		l_len = s_t$fuzz(l_buf, s_sites[a_site].fmax, s_sites[a_site].alpha);
		l_changed += (unsigned) s_t$one(&s_sites[a_site], l_buf, l_len, 0);
		}

	/*
	**  Texts that are nearly right: a legitimate one with a byte changed,
	**  put in or taken out, at every place, by every byte of the alphabet
	*/
	for ( unsigned k = 0; k < a_nok; k++ )
		{
		const char	*l_s = a_ok[k].s, *l_a = s_sites[a_site].alpha;
		size_t		l_n = s_t$len(&a_ok[k]), l_na = strlen(l_a);

		for ( size_t p = 0; p <= l_n; p++ )
			{
			if ( p < l_n )
				{
				memcpy(l_buf, l_s, l_n);
				memmove(l_buf + p, l_buf + p + 1, l_n - p - 1);
				l_mchanged += (unsigned) s_t$one(&s_sites[a_site], l_buf, l_n - 1, 0), l_nmut++;
				}

			for ( size_t c = 0; c <= l_na; c++ )
				{
				char	l_c = (c < l_na) ? l_a[c] : '\0';

				if ( p < l_n )
					{
					memcpy(l_buf, l_s, l_n);
					l_buf[p] = l_c;
					l_mchanged += (unsigned) s_t$one(&s_sites[a_site], l_buf, l_n, 0), l_nmut++;
					}

				memcpy(l_buf, l_s, p);
				l_buf[p] = l_c;
				memcpy(l_buf + p + 1, l_s + p, l_n - p);
				l_mchanged += (unsigned) s_t$one(&s_sites[a_site], l_buf, l_n + 1, 0), l_nmut++;
				}
			}
		}

	printf("  %-12s %u random texts, %u taken by the old code and refused now; %u near misses, %u of them\n",
		s_sites[a_site].name, T$K_NFUZZ, l_changed, l_nmut, l_mchanged);
}

#define	$N(a)	((unsigned) (sizeof(a) / sizeof((a)[0])))



/*
**  The corpora
*/
static	const T$TXT	s_hex_ok [] = {
	$T("5A3C9E1700000000"), $T("0000000000000000"), $T("FFFFFFFFFFFFFFFF"), $T("ffffffffffffffff"),
	$T("0123456789abcdef"), $T("0123456789ABCDEF"), $T("a1B2c3D4e5F60718")
	};
static	const T$TXT	s_hex_bad [] = {
	$T("0x3C9E1700000000"), $T("5A3C9E170000000"), $T("5A3C9E17000000000"), $T(" 5A3C9E170000000"), $T("5A3C9E170000000 "),
	$T("+5A3C9E170000000"), $T("-5A3C9E170000000"), $T("5A3C9E17G0000000"), $T(""), $TL("5A3C9E17\0000000"),
	$TL("5A3C9E1700000000\0"), $T("5A3C9E1700000000\n"), $T("5A3C:9E17:0000:00")
	};

static	const T$TXT	s_mac_ok [] = {
	$T("08-00-2B-E5-43-01"), $T("08:00:2b:e5:43:01"), $T("FF-FF-FF-FF-FF-FF"), $T("00-00-00-00-00-00"),
	$T("aB-cD-eF-01-23-45"), $T("AA:00:04:00:0A:04")
	};
static	const T$TXT	s_mac_bad [] = {
	$T("08-00:2B-E5-43-01"), $T("08:00:2B:E5:43-01"), $T("8-00-2B-E5-43-01"), $T("08-00-2B-E5-43-011"), $T("08-00-2B-E5-43"),
	$T("08.00.2B.E5.43.01"), $T("08-00-2B-E5-43-0g"), $T(" 08-00-2B-E5-43-01"), $T("08-00-2B-E5-43-01 "), $TL("08-00-2B-E5-43-01\0"),
	$T("0800-2BE5-4301"), $T("08002BE54301"), $T(""), $T("08--00-2B-E5-43-0"), $T("08-00-2B-E5-43-01\r\n"),
	$T("08-00-2B-E5-43-01-02-03-04-05-06-07-08-09-10-11-12-13-14-15-16")
	};

static	const T$TXT	s_ip_ok [] = {
	$T("192.168.42.10"), $T("1.2.3.4"), $T("255.255.255.255"), $T("0.0.0.1"), $T("10.0.0.0"), $T("1.0.0.0"), $T("100.10.1.0")
	};
static	const T$TXT	s_ip_bad [] = {
	$T("010.1.1.1"), $T("192.168.042.010"), $T("00.1.2.3"), $T("0.0.0.0"), $T("256.1.1.1"), $T("1.2.3"), $T("1.2.3.4."),
	$T(".1.2.3.4"), $T("1..2.3"), $T("1.2.3.4 "), $T(" 1.2.3.4"), $T("+1.2.3.4"), $T("1.2.3.-4"), $T("1.2.3.4x"),
	$T("1234.1.1.1"), $T(""), $T("0x1.2.3.4"), $TL("1.2.3.4\0x"), $T("1.2.3.44444444444444444444"), $T("1.2.3.4/24"),
	$T("1.2.3.4\n"), $T("::ffff:1.2.3.4")
	};

static	const T$TXT	s_size_ok [] = {
	$T("SIZE=246"), $T("SIZE=1482"), $T("size=1000"), $T("Size=0001000"), $T("SIZE=0246"), $T("sIzE=1024")
	};
static	const T$TXT	s_size_bad [] = {
	$T("SIZE=245"), $T("SIZE=1483"), $T("SIZE="), $T("SIZE= 1000"), $T("SIZE=\t1000"), $T("SIZE=+1000"), $T("SIZE=-1000"),
	$T("SIZE=1000x"), $T("SIZE=0x400"), $T("SIZE=99999999999999999999999"), $T("SIZE =1000"), $T("SIZE=1000 "),
	$T("SIZE"), $T("SIZ=1000"), $T("1000"), $TL("SIZE=1000\0"), $T("SIZE=18446744073709552616"), $T("SIZE=1000\n")
	};

static	const T$TXT	s_name_ok [] = {
	$T("DKA100"), $T("DKA0"), $T("DKB9999"), $T("DKZ1"), $T("DKA0000"), $T("DKA0100"), $T("DKC42")
	};
static	const T$TXT	s_name_bad [] = {
	$T("DKA"), $T("DKA10000"), $T("DK1100"), $T("DKa100"), $T("DKA-1"), $T("DKA+1"), $T("DKA 1"), $T("DKA1 "), $T("DUA100"),
	$T("DKA10x"), $TL("DKA1\0"), $T(""), $T("D"), $T("DK@100"), $T("DK[100"), $T("DKA0x1")
	};

static	const T$TXT	s_media_ok [] = {
	$T("RZ29"), $T("RRD42"), $T("RZ0"), $T("RZ127"), $T("RA081"), $T("RZ007"), $T("RF31"), $T("RA90"), $T("RX33")
	};
static	const T$TXT	s_media_bad [] = {
	$T("RZ128"), $T("RZ1000"), $T("R29"), $T("RRRD4"), $T("RZ"), $T("RZ-1"), $T("RZ+1"), $T("RZ 29"), $T("RZ29X"), $T("29"),
	$T("RZ0127"), $T("rz29"), $TL("RZ29\0"), $T(""), $T("RZ29 "), $T("RZ999")
	};

static	const T$TXT	s_sector_ok [] = {
	$T("512"), $T("1024"), $T("2048"), $T("4096"), $T("0512"), $T("000004096")
	};
static	const T$TXT	s_sector_bad [] = {
	$T("0"), $T("00"), $T("4294971392"), $T("4294967808"), $T("513"), $T("8192"), $T("256"), $T(""), $T("+512"), $T(" 512"),
	$T("512x"), $T("-512"), $T("0x200"), $T("99999999999999999999"), $T("3072"), $TL("512\0"), $T("512 ")
	};

static	const T$TXT	s_ipp_ok [] = {
	$T("192.168.42.5/24"), $T("192.168.42.5"), $T("10.0.0.1/8"), $T("10.0.0.1/30"), $T("192.168.42.5/024"), $T("0.0.0.0"),
	$T("172.16.0.1/12"), $T("255.255.255.254/30")
	};
static	const T$TXT	s_ipp_bad [] = {
	$T("192.168.42.5/7"), $T("192.168.42.5/31"), $T("192.168.42.5/"), $T("192.168.42.5/24x"), $T("192.168.42.5/ 24"),
	$T("192.168.42.5/+24"), $T("192.168.042.5"), $T("192.168.42.05/24"), $T("1.2.3"), $T("1.2.3.4."), $T("256.0.0.1"),
	$T("1.2.3.4 "), $T(" 1.2.3.4"), $T("1.2.3.4//24"), $T("1.2.3.4/24/24"), $TL("1.2.3.4/24\0"), $T("1.2.3.4/-24"),
	$T("1.2.3.4/99999999999999999999"), $T("")
	};

static	const T$TXT	s_gw_ok [] = {
	$T("192.168.42.1"), $T("10.0.0.254"), $T("0.0.0.0")
	};
static	const T$TXT	s_gw_bad [] = {
	$T("192.168.42.1/24"), $T("192.168.042.1"), $T("192.168.42.1 "), $T("192.168.42"), $T("")
	};

static	const T$TXT	s_opt_ok [] = {
	$T("512"), $T("1428"), $T("0"), $T("8"), $T("65464"), $T("1"), $T("255"), $T("18446744073709551615"), $T("000512"),
	$T("1468"), $T("5")
	};
static	const T$TXT	s_opt_bad [] = {
	$T(" 512"), $T("\t512"), $T("+512"), $T("-1"), $T("-0"), $T("512 "), $T("0x200"), $T(""), $T("18446744073709551616"),
	$T("99999999999999999999999"), $TL("512\0"), $T("5x12"), $T("octet")
	};

static	const T$TXT	s_port_ok [] = {
	$T("502"), $T("1502"), $T("1"), $T("65535"), $T("00502"), $T("0000502"),
	$T("00000000000502")				/* The old code took it, and ran past l_port [8]	*/
	};
static	const T$TXT	s_port_bad [] = {
	$T("0"), $T("65536"), $T(""), $T("+502"), $T(" 502"), $T("502x"), $T("0x1F6"), $T("-18446744073709551115"), $T("-1"),
	$T("99999999999999999999"), $T("502 "), $TL("502\0"), $T("[::1]")
	};

static	const T$TXT	s_hms_ok [] = {
	$T("12:30"), $T("12:30:45"), $T("0:0"), $T("23:59:59"), $T("00:00:00"), $T("7:05"), $T("007:05:009"), $T("1:2:3"), $T("23:59")
	};
static	const T$TXT	s_hms_bad [] = {
	$T("24:00"), $T("12:60"), $T("12:30:60"), $T("12"), $T(" 12:30"), $T("+12:30"), $T("12: 30"), $T("12:30:"), $T("12:30x"),
	$T("12:30:45:99"), $T("12:30:45 junk"), $T("-1:30"), $T("12:-0"), $T(""), $TL("12:30\0"), $T("12:30\n"), $T("12.30"),
	$T("12:-4294967266"), $T("99999999999:30"), $T(":30"), $T("12::30")
	};

/*
**  The output of a success for a few texts, by hand: the copies agree with
**  each other, these say both are right
*/
static	void	s_t$values	(void)
{
uint8_t		l_mac [6], l_key [8];
uint32_t	l_ip = 0;
unsigned	l_u = 0;
uint64_t	l_q = 0;
uint16_t	l_w = 0;
uint8_t		l_h = 0, l_m = 0, l_s = 0;
int		l_plen = 0;
size_t		l_pos = 99;

	$CHECK((1 & mh$mop_mac("08-00-2B-E5-43-01", 17, l_mac, NULL)) && !memcmp(l_mac, "\x08\x00\x2B\xE5\x43\x01", 6), "mop_mac octets");
	$CHECK((1 & mh$hex2bin("5A3C9E1700000000", 16, l_key, 8)) && !memcmp(l_key, "\x5A\x3C\x9E\x17\0\0\0\0", 8), "hex2bin octets");
	$CHECK((1 & mh$mop_ip("192.168.42.10", 13, &l_ip, NULL)) && (l_ip == 0xC0A82A0AU), "mop_ip host order");
	$CHECK((1 & mh$mop_size("size=1000", 9, &l_u, NULL)) && (l_u == 1000), "mop_size 1000");
	$CHECK((1 & mh$mscp_name("DKB9999", 7, &l_u, NULL)) && (l_u == 9999), "mscp_name 9999");
	$CHECK((1 & mh$mscp_media("DKA100", "RZ29", 4, &l_ip, NULL)) && (l_ip == 0x22E5A01DU), "mscp_media RZ29 %08X", l_ip);
	$CHECK((1 & mh$mscp_sector("4096", 4, &l_u, NULL)) && (l_u == 4096), "mscp_sector 4096");
	$CHECK((1 & mh$tftp_ipaddr("192.168.42.5/24", 15, &l_ip, &l_plen, NULL)) && (l_ip == 0xC0A82A05U) && (l_plen == 24), "ipaddr /24");
	$CHECK((1 & mh$tftp_ipaddr("192.168.42.5", 12, &l_ip, &l_plen, NULL)) && (l_plen == -1), "ipaddr no prefix");
	$CHECK((1 & mh$tftp_optval("18446744073709551615", 20, &l_q, NULL)) && (l_q == UINT64_MAX), "optval max");
	$CHECK((1 & mh$mbus_port("65535", 5, &l_w, NULL)) && (l_w == 65535), "port 65535");
	$CHECK((1 & mh$hms("23:59:58", 8, &l_h, &l_m, &l_s, NULL)) && (l_h == 23) && (l_m == 59) && (l_s == 58), "hms 23:59:58");
	$CHECK((1 & mh$hms("7:05", 4, &l_h, &l_m, &l_s, NULL)) && (l_h == 7) && (l_m == 5) && (l_s == 0), "hms 7:05, seconds 0");

	/*
	**  The column of a refusal: where the log points
	*/
	$CHECK((FAO$K_RANGE == mh$tftp_ipaddr("192.168.42.5/31", 15, &l_ip, &l_plen, &l_pos)) && (l_pos == 13), "ipaddr /31: RANGE at 13 (%u)", (unsigned) l_pos);
	$CHECK((FAO$K_TRAIL == mh$tftp_ipaddr("192.168.42.5/24", 15, &l_ip, NULL, &l_pos)) && (l_pos == 12), "gateway /24: TRAIL at 12 (%u)", (unsigned) l_pos);
	$CHECK(!(1 & mh$mop_ip("192.168.042.10", 14, &l_ip, &l_pos)) && (l_pos == 8), "mop_ip 042: at 8 (%u)", (unsigned) l_pos);
	$CHECK((FAO$K_TRAIL == mh$hms("12:30:45:99", 11, &l_h, &l_m, &l_s, &l_pos)) && (l_pos == 8), "hms :99: TRAIL at 8 (%u)", (unsigned) l_pos);
	$CHECK((FAO$K_RANGE == mh$mscp_sector("4294971392", 10, &l_u, &l_pos)) && (l_pos == 0), "sector overlong: RANGE at 0");
	$CHECK((FAO$K_RANGE == mh$mscp_media("DKA100", "RZ128", 5, &l_ip, &l_pos)) && (l_pos == 2), "media RZ128: RANGE at 2 (%u)", (unsigned) l_pos);
	$CHECK(!(1 & mh$mscp_name("DKA10x", 6, &l_u, &l_pos)) && (l_pos == 5), "name DKA10x: at 5 (%u)", (unsigned) l_pos);
	$CHECK(!(1 & mh$mbus_port("502x", 4, &l_w, &l_pos)) && (l_pos == 3), "port 502x: at 3 (%u)", (unsigned) l_pos);

	/*
	**  A text whose first fields are good and a later one is bad: the
	**  scanner has stored the good ones in its own area, the outputs of
	**  the routine stay as they were
	*/
	{
	static	const struct { unsigned site; const char *txt; } l_late [] = {
		{ T$K_HEX8, "5A3C9E17000000G0" }, { T$K_MAC, "08-00-2B-E5-43-0G" }, { T$K_MAC, "08-00-2B-E5-43-01x" },
		{ T$K_IP, "192.168.42.256" }, { T$K_IP, "192.168.42.10x" }, { T$K_SIZE, "SIZE=1000x" }, { T$K_NAME, "DKA100x" },
		{ T$K_MEDIA, "RZ29x" }, { T$K_SECTOR, "512x" }, { T$K_IPP, "192.168.42.5/24x" }, { T$K_IPP, "192.168.42.5/31" },
		{ T$K_GW, "192.168.42.1/24" }, { T$K_OPT, "512x" }, { T$K_PORT, "502x" }, { T$K_HMS, "12:30:4x" }, { T$K_HMS, "12:30x" }
		};

	for ( unsigned i = 0; i < $N(l_late); i++ )
		{
		uint8_t	l_v [16], l_ref [16];
		size_t	l_n = strlen(l_late[i].txt);
		char	*l_d = s_t$dup(l_late[i].txt, l_n);

		memset(l_v, 0x5C, sizeof(l_v));
		memset(l_ref, 0x5C, sizeof(l_ref));
		$CHECK(!(1 & s_sites[l_late[i].site].new(l_d, l_n, l_v)) && !memcmp(l_v, l_ref, sizeof(l_v)),
			"%s \"%s\": refused after good fields, outputs untouched", s_sites[l_late[i].site].name, l_late[i].txt);
		free(l_d);
		}
	}

	/*
	**  The old /MODBUS copied a port of 8 characters or more into l_port [8]
	*/
	{
	int	l_over = 0;

	$CHECK((1 & old_mbus_port("00000000502", &l_w, &l_over)) && l_over && (l_w == 502), "old /MODBUS=00000000502 ran past l_port");
	$CHECK((1 & mh$mbus_port("00000000502", 11, &l_w, NULL)) && (l_w == 502), "new /MODBUS=00000000502 is port 502");
	}

	/*
	**  hex2bin of the largest [n] and past it; 0 octets
	*/
	{
	static	char	l_hex [2 * 257];
	static	uint8_t	l_bin [257];

	memset(l_hex, 'f', sizeof(l_hex));
	$CHECK((1 & mh$hex2bin(l_hex, 2 * 256, l_bin, 256)) && (l_bin[255] == 0xFF), "hex2bin of 256 octets");
	$CHECK(!(1 & mh$hex2bin(l_hex, 2 * 257, l_bin, 257)), "hex2bin of 257 octets is refused (SCAN$K_MAXRPT)");
	$CHECK((1 & mh$hex2bin(l_hex, 0, l_bin, 0)), "hex2bin of 0 octets, as before");
	}
}



/*
**  The callers: a refused text is signalled by MH$_IVPARAM (the log has its
**  column), a good one is taken - through the routines of the server
*/
static	void	s_t$cfg	(
		ASC *		a_asc,
	const	char *		a_val
			)
{
	$ASCLEN(a_asc) = (unsigned char) strlen(a_val);
	memcpy($ASCPTR(a_asc), a_val, strlen(a_val));
	$ASCPTR(a_asc)[$ASCLEN(a_asc)] = '\0';
}

static	void	s_t$callers	(void)
{
static	MH$PORT	s_port;
static	MH$CFG	s_cfg;
static	const char *l_badunit [] = {
	"DKA10x,/dev/null", "DKA100,/dev/null,SECTOR=0", "DKA100,/dev/null,SECTOR=4294971392", "DKA100,/dev/null,SECTOR=x",
	"DKA100,/dev/null,MEDIA=RZ128", "DKA100,/dev/null,MEDIA=RZ+1"
	};
static	const char *l_badsat [] = {
	"08-00:2B-E5-43-01,DKA100,SYS10", "08-00-2B-E5-43-01,DKA100,SYS10,SIZE=+1000", "08-00-2B-E5-43-01,DKA100,SYS10,IP=192.168.042.10"
	};

	s_t$cfg(&s_cfg.node, "MHUB");

	for ( unsigned i = 0; i < $N(l_badunit); i++ )
		{
		memset(&s_port, 0, sizeof(s_port));
		s_t$cfg(&s_cfg.unit[0], l_badunit[i]);
		$CHECK(MH$_IVPARAM == mh$mscp_init(&s_port, &s_cfg), "mh$mscp_init(/UNIT0=%s) is MH$_IVPARAM", l_badunit[i]);
		}

	$ASCLEN(&s_cfg.unit[0]) = 0;

	for ( unsigned i = 0; i < $N(l_badsat); i++ )
		{
		memset(&s_port, 0, sizeof(s_port));
		s_port.nunit = 1;
		snprintf(s_port.units[0].name, sizeof(s_port.units[0].name), "DKA100");
		s_t$cfg(&s_cfg.sat[0], l_badsat[i]);
		$CHECK(MH$_IVPARAM == mh$mop_init(&s_port, &s_cfg), "mh$mop_init(/SATELLITE0=%s) is MH$_IVPARAM", l_badsat[i]);
		}

	$ASCLEN(&s_cfg.sat[0]) = 0;

	memset(&s_port, 0, sizeof(s_port));
	s_t$cfg(&s_cfg.ipaddr, "192.168.042.5/24");
	$CHECK(MH$_IVPARAM == mh$tftp_init(&s_port, &s_cfg), "mh$tftp_init(/IPADDRESS=192.168.042.5/24) is MH$_IVPARAM");

	memset(&s_port, 0, sizeof(s_port));
	s_t$cfg(&s_cfg.ipaddr, "192.168.42.5/24");
	s_t$cfg(&s_cfg.gateway, "192.168.42.1/24");
	$CHECK(MH$_IVPARAM == mh$tftp_init(&s_port, &s_cfg), "mh$tftp_init(/GATEWAY=192.168.42.1/24) is MH$_IVPARAM");

	memset(&s_port, 0, sizeof(s_port));
	s_t$cfg(&s_cfg.gateway, "192.168.42.1");
	$CHECK((1 & mh$tftp_init(&s_port, &s_cfg)) && (s_port.ipaddr == 0xC0A82A05U) && (s_port.ipmask == 0xFFFFFF00U)
		&& (s_port.gateway == 0xC0A82A01U), "mh$tftp_init(/IPADDRESS=192.168.42.5/24 /GATEWAY=192.168.42.1)");

	$CHECK(MH$_IVPARAM == mh$mbus_start("+502"), "mh$mbus_start(+502) is MH$_IVPARAM");
	$CHECK(MH$_IVPARAM == mh$mbus_start("127.0.0.1:00000000000502x"), "mh$mbus_start(127.0.0.1:00000000000502x) is MH$_IVPARAM");
	$CHECK(MH$_IVPARAM == mh$mbus_start("127.0.0.1:0"), "mh$mbus_start(127.0.0.1:0) is MH$_IVPARAM");
}



int	main	(void)
{
	mh$inimsg();
	printf("T_SCAN: texts the old code took and the new one refuses (intended):\n");

	s_t$legit(T$K_HEX8, s_hex_ok, $N(s_hex_ok));		s_t$hostile(T$K_HEX8, s_hex_bad, $N(s_hex_bad));
	s_t$legit(T$K_MAC, s_mac_ok, $N(s_mac_ok));		s_t$hostile(T$K_MAC, s_mac_bad, $N(s_mac_bad));
	s_t$legit(T$K_IP, s_ip_ok, $N(s_ip_ok));		s_t$hostile(T$K_IP, s_ip_bad, $N(s_ip_bad));
	s_t$legit(T$K_SIZE, s_size_ok, $N(s_size_ok));		s_t$hostile(T$K_SIZE, s_size_bad, $N(s_size_bad));
	s_t$legit(T$K_NAME, s_name_ok, $N(s_name_ok));		s_t$hostile(T$K_NAME, s_name_bad, $N(s_name_bad));
	s_t$legit(T$K_MEDIA, s_media_ok, $N(s_media_ok));	s_t$hostile(T$K_MEDIA, s_media_bad, $N(s_media_bad));
	s_t$legit(T$K_SECTOR, s_sector_ok, $N(s_sector_ok));	s_t$hostile(T$K_SECTOR, s_sector_bad, $N(s_sector_bad));
	s_t$legit(T$K_IPP, s_ipp_ok, $N(s_ipp_ok));		s_t$hostile(T$K_IPP, s_ipp_bad, $N(s_ipp_bad));
	s_t$legit(T$K_GW, s_gw_ok, $N(s_gw_ok));		s_t$hostile(T$K_GW, s_gw_bad, $N(s_gw_bad));
	s_t$legit(T$K_OPT, s_opt_ok, $N(s_opt_ok));		s_t$hostile(T$K_OPT, s_opt_bad, $N(s_opt_bad));
	s_t$legit(T$K_PORT, s_port_ok, $N(s_port_ok));		s_t$hostile(T$K_PORT, s_port_bad, $N(s_port_bad));
	s_t$legit(T$K_HMS, s_hms_ok, $N(s_hms_ok));		s_t$hostile(T$K_HMS, s_hms_bad, $N(s_hms_bad));

	printf("T_SCAN: %d legitimate texts, the same result; %d hostile texts refused, %d of them the old code took\n",
		s_nlegit, s_nhostile, s_changed);

	/*
	**  Every number of a field in full: 0 ... 65535 for the 16-bit ones, the
	**  octets of an address, the hours and minutes
	*/
	for ( unsigned v = 0; v <= 70000; v++ )
		{
		char	l_b [64];
		int	l_n;

		l_n = snprintf(l_b, sizeof(l_b), "%u", v);
		s_t$one(&s_sites[T$K_PORT], l_b, (size_t) l_n, (v >= 1) && (v <= 65535));
		s_t$one(&s_sites[T$K_OPT], l_b, (size_t) l_n, 1);
		s_t$one(&s_sites[T$K_SECTOR], l_b, (size_t) l_n, (v >= 512) && (v <= 4096) && !(v & (v - 1)));
		l_n = snprintf(l_b, sizeof(l_b), "SIZE=%u", v);
		s_t$one(&s_sites[T$K_SIZE], l_b, (size_t) l_n, (v >= 246) && (v <= 1482));
		l_n = snprintf(l_b, sizeof(l_b), "DKA%u", v);
		s_t$one(&s_sites[T$K_NAME], l_b, (size_t) l_n, v <= 9999);
		l_n = snprintf(l_b, sizeof(l_b), "RZ%u", v);
		s_t$one(&s_sites[T$K_MEDIA], l_b, (size_t) l_n, v <= 127);
		l_n = snprintf(l_b, sizeof(l_b), "10.%u.1.2/24", v);
		s_t$one(&s_sites[T$K_IPP], l_b, (size_t) l_n, v <= 255);
		l_n = snprintf(l_b, sizeof(l_b), "1.2.3.%u", v);
		s_t$one(&s_sites[T$K_IP], l_b, (size_t) l_n, v <= 255);
		l_n = snprintf(l_b, sizeof(l_b), "%u:%02u", v / 100, v % 100);
		s_t$one(&s_sites[T$K_HMS], l_b, (size_t) l_n, (v / 100 <= 23) && (v % 100 <= 59));
		l_n = snprintf(l_b, sizeof(l_b), "12:%02u:%02u", v / 100 % 100, v % 100);
		s_t$one(&s_sites[T$K_HMS], l_b, (size_t) l_n, (v / 100 % 100 <= 59) && (v % 100 <= 59));
		}

	s_t$values();
	s_t$callers();

	printf("T_SCAN: random corpora:\n");

	s_t$fuzzsite(T$K_HEX8, s_hex_ok, $N(s_hex_ok));
	s_t$fuzzsite(T$K_MAC, s_mac_ok, $N(s_mac_ok));
	s_t$fuzzsite(T$K_IP, s_ip_ok, $N(s_ip_ok));
	s_t$fuzzsite(T$K_SIZE, s_size_ok, $N(s_size_ok));
	s_t$fuzzsite(T$K_NAME, s_name_ok, $N(s_name_ok));
	s_t$fuzzsite(T$K_MEDIA, s_media_ok, $N(s_media_ok));
	s_t$fuzzsite(T$K_SECTOR, s_sector_ok, $N(s_sector_ok));
	s_t$fuzzsite(T$K_IPP, s_ipp_ok, $N(s_ipp_ok));
	s_t$fuzzsite(T$K_GW, s_gw_ok, $N(s_gw_ok));
	s_t$fuzzsite(T$K_OPT, s_opt_ok, $N(s_opt_ok));
	s_t$fuzzsite(T$K_PORT, s_port_ok, $N(s_port_ok));
	s_t$fuzzsite(T$K_HMS, s_hms_ok, $N(s_hms_ok));

	printf("T_SCAN: %d check(s), %d failed\n", s_checks, s_fails);

	return	s_fails ? 1 : 0;
}
