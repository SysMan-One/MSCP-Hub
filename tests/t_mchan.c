#define	__MODULE__	"T_MCHAN"
#define	__IDENT__	"X.01-23ECO04"
#define	__REV__		"1.23.4"

/*
**++
**
**  FACILITY:	MSCPHUB - MSCP disk server for OpenVMS nodes, over NISCA
**
**  MODULE:	t_mchan.c
**
**  ABSTRACT:	Unit tests of a node of two adapters on the LAN of the server:
**		the server stands for ALPHA2 (65533) and ALPHA1 (65534) has
**		its EWA (08-00-2B-E5-40-01, the reference frames, a buffer of
**		1426) and an EIA (08-00-2B-E5-41-01, the same frames from
**		another address, a buffer of 8100).  The second channel serves
**		the circuit of the first: its packets are taken, ours go by the
**		channel of the larger buffer, with its channel sequence number;
**		the circuit lives while one channel of the node is open; the
**		entry of a node given to a new one when the table of the nodes
**		is full takes its circuit with it; so does an entry that comes
**		as another node - its connections end at once, the channels of
**		the adapters it had are restarted and a new START on them
**		opens a new circuit.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  26-OCT-2026
**
**  MODIFICATION HISTORY:
**
**		26-OCT-2026	RRL	X01-23 : Initial revision.
**
**		29-NOV-2026	RRL	X01-23ECO1 : the circuits are freed by MH$TR_CLOSE(ALL), pool and all: the test
**						is clean under LeakSanitizer (TheWorks 48-114).
**		29-NOV-2026	RRL	X01-23ECO2 : the table of the nodes full: the entry of ALPHA1 taken by a
**						new node, its circuit freed - closed, and open after the
**						entry became an adapter of another node; the heap shrinks
**						by the circuit, so a plain build sees a leak too (TheWorks
**						todo of 29-NOV-2026).
**		29-NOV-2026	RRL	X01-23ECO3 : the EWA comes back as ALPHA9 while the EIA carries the
**						circuit, a connection of DUDRIVER and a READ the disk has on
**						it: the circuit is closed and freed at that HELLO, the READ
**						left to the disk and freed when it comes back, ALPHA9 keeps its
**						own; the same as ALPHA8, a node not known (TheWorks todo of
**						29-NOV-2026).
**		29-NOV-2026	RRL	X.01-23ECO04 : at that HELLO the channel of the EIA is restarted, our
**						CCSTART to it alone; its VERF opens it again, its START a new
**						circuit, ALPHA9 untouched; ALPHA8 with a third adapter, the
**						EIB: both restarted, the EIA owns the EIB, the START by the
**						EIB opens the circuit of the EIA (TheWorks todo of
**						29-NOV-2026).
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<unistd.h>

/*
**  The heap of glibc 2.33 or later (MALLINFO2), when the allocator is its
**  own: not under ASan or TSan, which bring theirs (a build under
**  -fsanitize=leak alone is not told apart: its checks of the heap fail)
*/
#if	defined(__has_feature)
#if	__has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
#define	T$K_SANALLOC	1
#endif
#endif

#if	defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#ifndef	T$K_SANALLOC
#define	T$K_SANALLOC	1
#endif
#endif

#if	defined(__GLIBC__) && defined(__GLIBC_PREREQ) && !defined(T$K_SANALLOC)
#if	__GLIBC_PREREQ(2, 33)
#define	T$K_HEAP	1
#include	<malloc.h>
#endif
#endif

#include	"mh_def.h"
#include	"mscp.h"
#include	"t_frames.h"

#define	T$K_MAXTX	16

static	uint8_t		s_tx [T$K_MAXTX] [NISCA$K_MAXFRAME];
static	unsigned	s_txlen [T$K_MAXTX], s_ntx;
static	int		s_fails, s_checks;
static	uint8_t		s_lbreq [124];

#define	$CHECK(cond, what)	s_t$check((cond), (what), __LINE__)

#define	T$K_CC		(NISCA$K_SZ_LANHDR + NISCA$K_SZ_DX)
#define	T$K_TR		T$K_CC
#define	T$K_PAY15	(T$K_TR + NISCA$K_TR_LEN_V15)
#define	T$K_EIA_CHSEQ	5			/* LCL_CHAN_SEQ_NUM of the EIA's channel, not the EWA's 1	*/
#define	T$K_PPD		1			/* Of the PPC part: W LENGTH, W PPD MTYPE, the SCS header	*/
#define	T$K_HDR		(T$K_PPD + 4)
#define	T$K_BODY	(T$K_HDR + NISCA$K_SCS_BODY)
#define	T$K_CONID_A1	0xBD2F0006U		/* The CONID of the client				*/
#define	T$K_CONID_US	0x00010001U		/* Ours: the first CDT, generation 1			*/
#define	T$K_BNAME	0xC8200803U		/* The buffer of the client				*/

static	const uint8_t	s_ewa [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x40, 0x01 };
static	const uint8_t	s_eia [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x41, 0x01 };
static	const uint8_t	s_eib [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x43, 0x01 };



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Count one check, report a failed one.
**
**  FORMAL PARAMETERS:
**
**	a_ok		The outcome
**	a_what		What has been checked
**	a_line		Line of the check
**
**  RETURN VALUE:
**	STS$K_SUCCESS - passed; STS$K_ERROR - failed.
**--
*/
static	int	s_t$check	(
		int		a_ok,
	const	char *		a_what,
		int		a_line
			)
{
	s_checks++;

	if ( a_ok )
		return	STS$K_SUCCESS;

	s_fails++;
	fprintf(stderr, "T_MCHAN:%d: FAILED: %s\n", a_line, a_what);

	return	STS$K_ERROR;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The socket of the port, for the tests: the frames are kept here.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_frame		The frame
**	a_len		Its length
**
**  RETURN VALUE:
**	STS$K_SUCCESS; STS$K_ERROR - no room.
**--
*/
static	int	s_t$xmit	(
		MH$PORT *	a_port,
	const	uint8_t *	a_frame,
		unsigned	a_len
			)
{
	if ( s_ntx >= T$K_MAXTX )
		return	STS$K_ERROR;

	memcpy(s_tx[s_ntx], a_frame, (a_len < sizeof(s_tx[0])) ? a_len : sizeof(s_tx[0]));
	s_txlen[s_ntx++] = a_len;

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A frame of ALPHA1 sent by one of its adapters: a reference frame with
**	another source address; a CC message may be given another buffer.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_ref		The reference frame
**	a_len		Its length
**	a_mac		The adapter
**	a_bufsz		BUS_BUFFER_SIZE of a CC message, 0 - as it is
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$via	(
		MH$PORT *	a_port,
	const	uint8_t *	a_ref,
		unsigned	a_len,
	const	uint8_t *	a_mac,
		uint16_t	a_bufsz
			)
{
uint8_t	l_f [NISCA$K_MAXFRAME];

	memcpy(l_f, a_ref, a_len);
	memcpy(l_f + NISCA$K_SZ_MAC, a_mac, NISCA$K_SZ_MAC);

	/*
	**  The EIA: its own buffer and its own channel sequence number
	*/
	if ( a_bufsz )
		{
		nisca$put16(l_f + T$K_CC + NISCA$K_CC_BUS_BUFSZ, a_bufsz);
		nisca$put16(l_f + T$K_CC + NISCA$K_CC_LCL_CHSEQ, T$K_EIA_CHSEQ);
		}

	return	mh$cc_input(a_port, l_f, a_len);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A sequenced CON_REQ, or a bare ACK, of ALPHA1 by one of its adapters,
**	with the numbers given.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_mac		The adapter
**	a_seq		SEQ, 0 - a bare ACK
**	a_ack		ACK
**	a_chseq		RMT_CHAN_SEQ_NUM
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$tr	(
		MH$PORT *	a_port,
	const	uint8_t *	a_mac,
		uint16_t	a_seq,
		uint16_t	a_ack,
		uint16_t	a_chseq
			)
{
uint8_t		l_f [sizeof(s_lbreq)], *l_tr = l_f + T$K_TR;
unsigned	l_len = sizeof(s_lbreq);

	memcpy(l_f, s_lbreq, sizeof(s_lbreq));
	memcpy(l_f + NISCA$K_SZ_MAC, a_mac, NISCA$K_SZ_MAC);

	l_tr[NISCA$K_TR_FLAG] = (uint8_t) (a_seq ? (NISCA$M_TR_DATA | NISCA$M_TR_SEQ | NISCA$M_TR_ACK | NISCA$M_TR_RSVP)
		: (NISCA$M_TR_ACK | NISCA$M_TR_FLAG_EXT));
	nisca$put16(l_tr + NISCA$K_TR_ACK, a_ack);
	nisca$put16(l_tr + NISCA$K_TR_SEQ, a_seq);
	nisca$put16(l_tr + NISCA$K_TR_RMT_CHSEQ, a_chseq);
	nisca$put32(l_tr + NISCA$K_TR_ACK_SEQ, a_ack);
	nisca$put32(l_tr + NISCA$K_TR_MSG_SEQ, a_seq);

	if ( !a_seq )
		{
		l_len = T$K_PAY15;
		nisca$put16(l_f + NISCA$K_SZ_ETH, NISCA$K_SZ_DX + NISCA$K_TR_LEN_V15);
		}

	return	mh$cc_input(a_port, l_f, l_len);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	An SCS message of ALPHA1 made up from nothing, sequenced on its
**	circuit by one of its adapters, acknowledging all we have sent.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_vc		The circuit of ALPHA1
**	a_ch		The entry of the adapter: its address, its channel
**	a_mtype		The SCS message type
**	a_credit	Its credit
**	a_dst		DST_CONID
**	a_body		The body
**	a_blen		Its length
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$scs	(
		MH$PORT *	a_port,
	const	MH$VC *		a_vc,
	const	MH$NODE *	a_ch,
		unsigned	a_mtype,
		int		a_credit,
		uint32_t	a_dst,
	const	uint8_t *	a_body,
		unsigned	a_blen
			)
{
uint8_t		l_f [NISCA$K_MAXFRAME], *l_tr = l_f + T$K_TR, *l_p = l_f + T$K_PAY15;
unsigned	l_len = T$K_PAY15 + T$K_BODY + a_blen;
uint32_t	l_seq = a_vc->hsr + 1, l_ack = a_vc->nsu - 1;

	memcpy(l_f, s_conreq_alpha1, T$K_PAY15);
	memcpy(l_f + NISCA$K_SZ_MAC, a_ch->mac, NISCA$K_SZ_MAC);
	nisca$put16(l_f + NISCA$K_SZ_ETH, (uint16_t) (l_len - NISCA$K_SZ_LANHDR));
	l_tr[NISCA$K_TR_FLAG] = NISCA$M_TR_DATA | NISCA$M_TR_SEQ | NISCA$M_TR_ACK | NISCA$M_TR_FLAG_EXT;
	nisca$put16(l_tr + NISCA$K_TR_SEQ, (uint16_t) l_seq);
	nisca$put32(l_tr + NISCA$K_TR_MSG_SEQ, l_seq);
	nisca$put16(l_tr + NISCA$K_TR_ACK, (uint16_t) l_ack);
	nisca$put32(l_tr + NISCA$K_TR_ACK_SEQ, l_ack);
	nisca$put16(l_tr + NISCA$K_TR_RMT_CHSEQ, a_ch->lcl_chseq);

	l_p[0] = NISCA$K_PPC_SNT_SEQ;
	nisca$put16(l_p + T$K_PPD, (uint16_t) (NISCA$K_SCS_OVHD + a_blen));
	nisca$put16(l_p + T$K_PPD + 2, NISCA$K_PPD_SCS_MSG);
	nisca$put16(l_p + T$K_HDR + NISCA$K_SCS_MTYPE, (uint16_t) a_mtype);
	nisca$put16(l_p + T$K_HDR + NISCA$K_SCS_CREDIT, (uint16_t) (int16_t) a_credit);
	nisca$put32(l_p + T$K_HDR + NISCA$K_SCS_DST_CONID, a_dst);
	nisca$put32(l_p + T$K_HDR + NISCA$K_SCS_SRC_CONID, T$K_CONID_A1);
	memcpy(l_p + T$K_BODY, a_body, a_blen);

	return	mh$cc_input(a_port, l_f, l_len);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A command of DUDRIVER, 36 octets, on the connection of the disk class
**	driver: READ and the like get BYTE_CNT, the buffer of the client and
**	LBN.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_vc		The circuit of ALPHA1
**	a_ch		The entry of the adapter that sends it
**	a_ref		CMD_REF
**	a_unit		The unit
**	a_op		The opcode
**	a_bcnt		BYTE_CNT
**	a_lbn		LBN
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$mscp	(
		MH$PORT *	a_port,
	const	MH$VC *		a_vc,
	const	MH$NODE *	a_ch,
		uint32_t	a_ref,
		uint16_t	a_unit,
		uint8_t		a_op,
		uint32_t	a_bcnt,
		uint32_t	a_lbn
			)
{
uint8_t	l_cmd [36] = {0};

	nisca$put32(l_cmd + MSCP$K_CMD_REF, a_ref);
	nisca$put16(l_cmd + MSCP$K_UNIT, a_unit);
	l_cmd[MSCP$K_OPCODE] = a_op;
	nisca$put32(l_cmd + MSCP$K_BYTE_CNT, a_bcnt);
	nisca$put32(l_cmd + MSCP$K_BUFFER + NISCA$K_BD_BOFF, 0);
	nisca$put32(l_cmd + MSCP$K_BUFFER + NISCA$K_BD_BNAME, T$K_BNAME);
	nisca$put32(l_cmd + MSCP$K_BUFFER + NISCA$K_BD_RCONID, T$K_CONID_US);
	nisca$put32(l_cmd + MSCP$K_LBN, a_lbn);

	return	s_t$scs(a_port, a_vc, a_ch, NISCA$K_SCS_APPL_MSG, 1, T$K_CONID_US, l_cmd, sizeof(l_cmd));
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A HELLO of another node: the one of ALPHA1 with another source
**	address and another SCSNODE.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_mac		Its adapter
**	a_name		Its SCSNODE, ASCIZ, 6 characters at most
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$hello	(
		MH$PORT *	a_port,
	const	uint8_t *	a_mac,
	const	char *		a_name
			)
{
uint8_t	l_f [sizeof(s_hello_alpha1)], *l_cc = l_f + T$K_CC;

	memcpy(l_f, s_hello_alpha1, sizeof(l_f));
	memcpy(l_f + NISCA$K_SZ_MAC, a_mac, NISCA$K_SZ_MAC);

	l_cc[NISCA$K_CC_NODENAME] = NISCA$K_SZ_NODENAME;
	memset(l_cc + NISCA$K_CC_NODENAME + 1, ' ', NISCA$K_SZ_NODENAME);
	memcpy(l_cc + NISCA$K_CC_NODENAME + 1, a_name, strnlen(a_name, NISCA$K_SZ_NODENAME));

	return	mh$cc_input(a_port, l_f, sizeof(l_f));
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The VERF of ALPHA1 by one of its adapters, of a buffer of 8100: the
**	CCSTART of the reference frames with the type of a VERF.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_mac		The adapter
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$verf	(
		MH$PORT *	a_port,
	const	uint8_t *	a_mac
			)
{
uint8_t	l_f [sizeof(s_ccstart_alpha1)], *l_cc = l_f + T$K_CC;

	memcpy(l_f, s_ccstart_alpha1, sizeof(l_f));
	l_cc[NISCA$K_CC_MSG] = (uint8_t) ((l_cc[NISCA$K_CC_MSG] & ~NISCA$M_CC_TYPE) | NISCA$K_CC_VERF);

	return	s_t$via(a_port, l_f, sizeof(l_f), a_mac, 8100);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A TR frame of the reference ones (START, ACK) by one of the adapters
**	of ALPHA1, on the incarnation of its channel given.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_ref		The reference frame
**	a_len		Its length
**	a_mac		The adapter
**	a_chseq		RMT_CHAN_SEQ_NUM
**
**  RETURN VALUE:
**	The condition value of MH$CC_INPUT.
**--
*/
static	int	s_t$path	(
		MH$PORT *	a_port,
	const	uint8_t *	a_ref,
		unsigned	a_len,
	const	uint8_t *	a_mac,
		uint16_t	a_chseq
			)
{
uint8_t	l_f [NISCA$K_MAXFRAME];

	memcpy(l_f, a_ref, a_len);
	nisca$put16(l_f + T$K_TR + NISCA$K_TR_RMT_CHSEQ, a_chseq);

	return	s_t$via(a_port, l_f, a_len, a_mac, 0);
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	How many of the frames sent went to an adapter, and how many of them
**	were CC messages of a type.
**
**  FORMAL PARAMETERS:
**
**	a_mac		The adapter
**	a_type		NISCA$K_CC_*
**	a_ncc		Output: the CC messages of the type
**
**  RETURN VALUE:
**	The frames to the adapter.
**--
*/
static	unsigned s_t$sent	(
	const	uint8_t *	a_mac,
		unsigned	a_type,
		unsigned *	a_ncc
			)
{
unsigned	l_n = 0;

	*a_ncc = 0;

	for ( unsigned i = 0; i < s_ntx; i++ )
		{
		if ( memcmp(s_tx[i], a_mac, NISCA$K_SZ_MAC) )
			continue;

		l_n++;

		if ( (s_tx[i][T$K_CC] & NISCA$M_CC_CCFLG) && ((s_tx[i][T$K_CC + NISCA$K_CC_MSG] & NISCA$M_CC_TYPE) == a_type) )
			(*a_ncc)++;
		}

	return	l_n;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The octets of the heap in use, to see that a circuit is freed in a
**	build without LeakSanitizer.
**
**  FORMAL PARAMETERS:
**
**	None.
**
**  RETURN VALUE:
**	The octets; 0 - not known (not glibc 2.33 or later, or a build under
**	ASan or TSan, whose allocator is not the one of glibc).
**--
*/
static	size_t	s_t$heap	(void)
{
#ifdef	T$K_HEAP
struct mallinfo2	l_mi = mallinfo2();

	return	l_mi.uordblks + l_mi.hblkhd;
#else
	return	0;
#endif
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Fill the table of the nodes: a HELLO of a node of its own from each
**	free entry, 08-00-2B-E5-50-nn, NODEnn.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**
**  RETURN VALUE:
**	STS$K_SUCCESS.
**--
*/
static	int	s_t$fill	(
		MH$PORT *	a_port
			)
{
uint8_t	l_mac [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x50, 0x00 };
char	l_name [NISCA$K_SZ_NODENAME + 1];

	for ( unsigned i = a_port->nnode; i < MH$K_MAXNODE; i++ )
		{
		l_mac[5] = (uint8_t) i;
		snprintf(l_name, sizeof(l_name), "NODE%02u", i);
		s_t$hello(a_port, l_mac, l_name);
		s_ntx = 0;
		}

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Run the 20 ms clock; a HELLO of ALPHA1 every second by the adapters
**	given, so that their channels stay open.
**
**  FORMAL PARAMETERS:
**
**	a_port		The port context
**	a_ticks		How many ticks
**	a_ewa		1 - the EWA says HELLO
**	a_eia		1 - the EIA says HELLO
**
**  RETURN VALUE:
**	STS$K_SUCCESS.
**--
*/
static	int	s_t$run	(
		MH$PORT *	a_port,
		unsigned	a_ticks,
		int		a_ewa,
		int		a_eia
			)
{
	for ( unsigned i = 0; i < a_ticks; i++ )
		{
		if ( !(i % MH$K_TICKS_SEC) )
			{
			if ( a_ewa )
				s_t$via(a_port, s_hello_alpha1, sizeof(s_hello_alpha1), s_ewa, 0);

			if ( a_eia )
				s_t$via(a_port, s_hello_alpha1, sizeof(s_hello_alpha1), s_eia, 8100);
			}

		mh$cc_tick(a_port);
		}

	return	STS$K_SUCCESS;
}



/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A port made up as ALPHA2 on a LAN of jumbo frames, with ALPHA1 on it
**	by both adapters: the channels of the EWA and of the EIA open, the
**	circuit open over them.
**
**  FORMAL PARAMETERS:
**
**	a_port		Output: the port context; the circuit of an earlier
**			one is freed
**
**  RETURN VALUE:
**	STS$K_SUCCESS.
**--
*/
static	int	s_t$setup	(
		MH$PORT *	a_port
			)
{
static	const uint8_t	s_mac [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x40, 0x02 };

	mh$tr_closeall(a_port);

	memset(a_port, 0, sizeof(*a_port));

	a_port->sd		= -1;
	a_port->xmit		= s_t$xmit;
	a_port->group		= 4242;
	a_port->sysid		= 65533;
	a_port->mtu		= 9000;
	a_port->bufsz		= 9000 - NISCA$K_SZ_PAD - MH$K_LAN_OVHD;
	a_port->announcing	= 1;
	a_port->next_hello	= (uint64_t) -1;
	a_port->incarn		= 0x00BC3C8BC2EC7380ULL;
	memcpy(a_port->mac, s_mac, NISCA$K_SZ_MAC);
	memcpy(a_port->ifname, "EIA", 4);
	nisca$group_mac(a_port->group, a_port->gmac);
	mh$hex2bin("5A3C9E1700000000", 16, a_port->auth, MH$K_SZ_AUTH);
	a_port->ccname[0] = NISCA$K_SZ_NODENAME;
	memcpy(a_port->ccname + 1, "ALPHA2", NISCA$K_SZ_NODENAME);
	a_port->devname[0] = 3;
	memcpy(a_port->devname + 1, "EIA", 3);

	s_t$via(a_port, s_ccstart_alpha1, sizeof(s_ccstart_alpha1), s_ewa, 0);
	s_t$via(a_port, s_vack_alpha1, sizeof(s_vack_alpha1), s_ewa, 0);
	s_t$via(a_port, s_start_alpha1, sizeof(s_start_alpha1), s_ewa, 0);
	s_t$via(a_port, s_ack_alpha1, sizeof(s_ack_alpha1), s_ewa, 0);
	s_t$via(a_port, s_ccstart_alpha1, sizeof(s_ccstart_alpha1), s_eia, 8100);
	s_t$via(a_port, s_vack_alpha1, sizeof(s_vack_alpha1), s_eia, 8100);

	s_ntx = 0;

	return	STS$K_SUCCESS;
}



int	main	(void)
{
static	MH$PORT	s_port;
static	const uint8_t	s_mac [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x40, 0x02 };
MH$PORT		*l_port = &s_port;
MH$NODE		*l_a1, *l_a1b;
MH$VC		*l_vc;
uint16_t	l_seq, l_our = 0;

	mh$inimsg();

	memcpy(s_lbreq, s_conreq_alpha1, sizeof(s_lbreq));
	memcpy(s_lbreq + T$K_PAY15 + 1 + NISCA$K_PPD_DATA + NISCA$K_SCS_BODY + NISCA$K_SCS_DST_PROC, "VMS$LOOPBACK    ", 16);

	/*
	**  ALPHA2 on a LAN of jumbo frames
	*/
	l_port->sd		= -1;
	l_port->xmit		= s_t$xmit;
	l_port->group		= 4242;
	l_port->sysid		= 65533;
	l_port->mtu		= 9000;
	l_port->bufsz		= 9000 - NISCA$K_SZ_PAD - MH$K_LAN_OVHD;
	l_port->announcing	= 1;
	l_port->next_hello	= (uint64_t) -1;
	l_port->incarn		= 0x00BC3C8BC2EC7380ULL;
	memcpy(l_port->mac, s_mac, NISCA$K_SZ_MAC);
	memcpy(l_port->ifname, "EIA", 4);
	nisca$group_mac(l_port->group, l_port->gmac);
	mh$hex2bin("5A3C9E1700000000", 16, l_port->auth, MH$K_SZ_AUTH);
	l_port->ccname[0] = NISCA$K_SZ_NODENAME;
	memcpy(l_port->ccname + 1, "ALPHA2", NISCA$K_SZ_NODENAME);
	l_port->devname[0] = 3;
	memcpy(l_port->devname + 1, "EIA", 3);

	/*
	**  The channel of the EWA and the circuit over it
	*/
	s_t$via(l_port, s_ccstart_alpha1, sizeof(s_ccstart_alpha1), s_ewa, 0);
	s_t$via(l_port, s_vack_alpha1, sizeof(s_vack_alpha1), s_ewa, 0);
	s_t$via(l_port, s_start_alpha1, sizeof(s_start_alpha1), s_ewa, 0);
	s_t$via(l_port, s_ack_alpha1, sizeof(s_ack_alpha1), s_ewa, 0);
	l_a1 = &l_port->nodes[0];
	l_vc = l_a1->vc;
	$CHECK((l_port->nnode == 1) && (l_a1->state == MH$K_CH_OPEN) && !l_a1->owner && l_vc && (l_vc->pbstate == MH$K_PB_OPEN),
		"the EWA of ALPHA1: the channel and the circuit are open");
	$CHECK(mh$cc_bufsz(l_port, l_a1) == l_a1->bufsz, "... a block goes in the buffer of the EWA");

	/*
	**  The channel of the EIA: another entry, of the same node, a buffer of 8100
	*/
	s_ntx = 0;
	s_t$via(l_port, s_ccstart_alpha1, sizeof(s_ccstart_alpha1), s_eia, 8100);
	l_a1b = &l_port->nodes[1];
	$CHECK((l_port->nnode == 2) && (l_a1b->owner == l_a1) && !memcmp(l_a1b->mac, s_eia, 6), "the EIA of ALPHA1: an adapter of the node");
	$CHECK((s_ntx == 1) && !memcmp(s_tx[0], s_eia, 6) && (s_tx[0][T$K_CC] & NISCA$M_CC_TYPE) == NISCA$K_CC_VERF,
		"... its CCSTART: our VERF to the EIA");
	s_t$via(l_port, s_vack_alpha1, sizeof(s_vack_alpha1), s_eia, 8100);
	$CHECK((l_a1b->state == MH$K_CH_OPEN) && (l_a1b->bufsz == 8100) && !l_a1b->vc && (l_a1->vc == l_vc) && (l_vc->pbstate == MH$K_PB_OPEN),
		"... its VACK: the channel is open, no circuit of its own, that of the node goes on");
	$CHECK(mh$cc_bufsz(l_port, l_a1) == 8100, "... a block goes in 8100 now");
	$CHECK((mh$cc_chan(l_port, l_a1, 5000) == l_a1b) && (mh$cc_chan(l_port, l_a1, 100) == l_a1b), "... and the circuit goes by the EIA");

	/*
	**  A CON_REQ by the EIA: taken by the circuit of the node; the answer
	**  goes by the EIA, with the channel sequence number of the EIA
	*/
	s_ntx = 0;
	l_seq = (uint16_t) (l_vc->hsr + 1);
	s_t$tr(l_port, s_eia, l_seq, (uint16_t) l_vc->lar, l_a1b->lcl_chseq);
	$CHECK((l_vc->hsr == l_seq) && (s_ntx == 1), "CON_REQ by the EIA: taken by the circuit, answered");
	$CHECK((s_ntx == 1) && !memcmp(s_tx[0], s_eia, 6) && (l_a1b->rmt_chseq == T$K_EIA_CHSEQ)
		&& (nisca$get16(s_tx[0] + T$K_TR + NISCA$K_TR_RMT_CHSEQ) == T$K_EIA_CHSEQ),
		"... the answer goes to the EIA, with its channel sequence number, 5");
	l_our = nisca$get16(s_tx[0] + T$K_TR + NISCA$K_TR_SEQ);

	/*
	**  A packet of another incarnation of the EIA's channel is not taken
	*/
	s_ntx = 0;
	s_t$tr(l_port, s_eia, (uint16_t) (l_seq + 1), (uint16_t) l_vc->lar, (uint16_t) (l_a1b->lcl_chseq + 7));
	$CHECK(!s_ntx && (l_vc->hsr == l_seq) && (l_port->tr_old == 1), "a packet of an old channel of the EIA: dropped");

	/*
	**  ALPHA1 acknowledges by the EWA: a circuit takes its ACKs by any channel
	*/
	s_t$tr(l_port, s_ewa, 0, l_our, l_a1->lcl_chseq);
	$CHECK(!l_vc->nxmt, "the ACK by the EWA: nothing outstanding");

	/*
	**  The EWA falls silent: its channel closes, the circuit stays - the
	**  EIA carries it
	*/
	s_t$run(l_port, MH$K_LISTEN_TMO + MH$K_TICKS_SEC, 0, 1);
	$CHECK((l_a1->state != MH$K_CH_OPEN) && (l_a1b->state == MH$K_CH_OPEN) && (l_vc->pbstate == MH$K_PB_OPEN),
		"the EWA silent: its channel closed, the circuit open over the EIA");

	s_ntx = 0;
	l_seq = (uint16_t) (l_vc->hsr + 1);
	s_t$tr(l_port, s_eia, l_seq, (uint16_t) l_vc->lar, l_a1b->lcl_chseq);
	$CHECK((l_vc->hsr == l_seq) && (s_ntx >= 1) && !memcmp(s_tx[0], s_eia, 6), "... a CON_REQ: answered by the EIA");
	l_our = nisca$get16(s_tx[0] + T$K_TR + NISCA$K_TR_SEQ);
	s_t$tr(l_port, s_eia, 0, l_our, l_a1b->lcl_chseq);
	$CHECK(!l_vc->nxmt, "... its ACK by the EIA: nothing outstanding");

	/*
	**  The EIA falls silent too: the circuit goes with the last channel
	*/
	s_t$run(l_port, MH$K_LISTEN_TMO + MH$K_TICKS_SEC, 0, 0);
	$CHECK((l_a1b->state != MH$K_CH_OPEN) && (l_vc->pbstate == MH$K_PB_CLOSED), "the EIA silent too: the circuit is closed");

	/*
	**  A node of one adapter is as before: a packet that does not fit the
	**  channel goes to the owner all the same
	*/
	$CHECK(mh$cc_chan(l_port, l_a1, 5000) == l_a1, "no channel open: the owner");

	/*
	**  A packet of 5000 octets goes by the EIA; the EIA falls silent with
	**  it unacknowledged.  It fits the EWA no more: it is not sent there,
	**  and the circuit fails at once instead of after 30 retransmissions
	*/
	s_t$setup(l_port);
	l_a1 = &l_port->nodes[0];
	l_a1b = &l_port->nodes[1];
	l_vc = l_a1->vc;
	$CHECK(l_vc && (l_vc->pbstate == MH$K_PB_OPEN) && (l_a1b->state == MH$K_CH_OPEN) && (l_a1b->owner == l_a1), "both channels again, the circuit open");

	{
	uint8_t		l_big [5000] = {0};
	unsigned	l_jumbo = 0, l_ticks = 0;

	nisca$put16(l_big + NISCA$K_PPD_LENGTH, sizeof(l_big) - NISCA$K_PPD_DATA);
	nisca$put16(l_big + NISCA$K_PPD_MTYPE, NISCA$K_PPD_SCS_MSG);
	mh$tr_send_seq(l_port, l_a1, l_big, sizeof(l_big));
	$CHECK((s_ntx == 1) && !memcmp(s_tx[0], s_eia, 6) && (s_txlen[0] > 5000) && (l_vc->nxmt == 1), "5000 octets: by the EIA, unacknowledged");

	/*
	**  The EIA silent; the EWA says HELLO.  Count the ticks from the
	**  close of the EIA to the failure of the circuit
	*/
	for ( unsigned i = 0; (i < 30 * MH$K_TICKS_SEC) && (l_vc->pbstate != MH$K_PB_CLOSED); i++ )
		{
		s_ntx = (s_ntx >= T$K_MAXTX - 2) ? 0 : s_ntx;
		s_t$run(l_port, 1, !(i % MH$K_TICKS_SEC), 0);

		for ( unsigned j = 0; j < s_ntx; j++ )
			l_jumbo += !memcmp(s_tx[j], s_ewa, 6) && (s_txlen[j] > MH$K_LAN_ETHMTU + NISCA$K_SZ_ETH);

		l_ticks += (l_a1b->state != MH$K_CH_OPEN);
		}

	$CHECK((l_a1b->state != MH$K_CH_OPEN) && (l_vc->pbstate == MH$K_PB_CLOSED), "the EIA closed: the circuit failed");
	$CHECK(l_ticks && (l_ticks <= MH$K_TR_RTO_MAX + 2), "... at its next retransmission, not after 30");
	$CHECK(!l_jumbo, "... and no jumbo frame went to the EWA");
	}

	/*
	**  The table of the nodes full: a new node takes the entry unheard of
	**  the longest that has no channel - the EWA of ALPHA1, the owner of
	**  a circuit closed with its channels.  The circuit and its packets go
	**  with the entry - the heap shrinks by them (glibc 2.33 or later, no
	**  ASan or TSan; under ASan LeakSanitizer tells) - the EIA owns itself
	**  now, the new node
	**  gets no circuit until its own START
	*/
	{
	static	const uint8_t	s_new [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x60, 0x01 };
	static	const uint8_t	s_new2 [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x60, 0x02 };
	static	const uint8_t	s_new3 [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x60, 0x03 };
	static	const uint8_t	s_new4 [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x60, 0x04 };
	static	const uint8_t	s_new5 [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x60, 0x05 };
	static	const uint8_t	s_a9 [NISCA$K_SZ_MAC] = { 0x08, 0x00, 0x2B, 0xE5, 0x42, 0x01 };
	MH$NODE		*l_a9;
	size_t		l_heap, l_poolsz;

	s_t$setup(l_port);
	l_a1 = &l_port->nodes[0];
	l_a1b = &l_port->nodes[1];
	l_vc = l_a1->vc;
	s_t$run(l_port, MH$K_LISTEN_TMO + MH$K_TICKS_SEC, 0, 0);
	$CHECK((l_a1->state == MH$K_CH_CLOSED) && (l_a1b->state == MH$K_CH_CLOSED) && (l_a1->vc == l_vc) && (l_vc->pbstate == MH$K_PB_CLOSED),
		"ALPHA1 silent: both channels closed, the circuit closed and kept");

	s_t$fill(l_port);
	$CHECK(l_port->nnode == MH$K_MAXNODE, "the table of the nodes is full");

	l_poolsz = (size_t) MH$K_TR_NPKT * l_vc->paysz;
	l_heap = s_t$heap();
	s_t$hello(l_port, s_new, "NEWBIE");
	$CHECK((l_port->nnode == MH$K_MAXNODE) && !memcmp(l_a1->mac, s_new, NISCA$K_SZ_MAC) && !strcmp(l_a1->name, "NEWBIE"),
		"a new node: the entry of the EWA is taken");
	$CHECK(!l_heap || (l_heap >= s_t$heap() + l_poolsz + sizeof(MH$VC)), "... its circuit freed, the packets with it");
	$CHECK(!l_a1->vc && !l_a1->owner && !l_a1b->owner, "... no circuit of its own yet, the EIA owns itself");

	s_t$hello(l_port, s_new2, "NEWBI2");
	$CHECK(!memcmp(l_a1b->mac, s_new2, NISCA$K_SZ_MAC) && !l_a1b->vc, "another one: the entry of the EIA, it had no circuit");

	/*
	**  The EWA comes back as ALPHA9, a node of the same system ID already
	**  known by another adapter, while the EIA carries the circuit - with
	**  a connection of DUDRIVER on it and a READ the disk has.  The channel
	**  of the EWA closes, the entry becomes an adapter of ALPHA9: the
	**  circuit of ALPHA1 has no channel any more - the EIA owns itself now
	**  - and goes at once, closed and freed with its packets.  The
	**  connection ends, the READ is left to the disk and freed when it
	**  comes back, nothing is sent for it.  The channel of the EIA, which
	**  carried the circuit, is restarted: our CCSTART to it, the only
	**  frame sent.  The circuit of ALPHA9 is not touched
	*/
	{
	static	MH$CFG	s_cfg;
	static	const uint8_t	s_b0 [4] = {0};
	char		l_img [] = "t_mchan_XXXXXX", l_spec [64];
	uint8_t		l_b [52];
	int		l_fd = mkstemp(l_img);
	MH$VC		*l_vc9;
	MH$NODE		*l_a1c;
	unsigned	l_norph, l_ncc, l_n;
	uint16_t	l_chseq;

	s_t$setup(l_port);
	l_a1 = &l_port->nodes[0];
	l_a1b = &l_port->nodes[1];
	l_vc = l_a1->vc;
	l_vc->window = l_vc->maxwin;

	$CHECK((l_fd >= 0) && !ftruncate(l_fd, 1024 * 1024), "a disk of 1 MB");
	close(l_fd);
	s_cfg.alloclass = 42;
	snprintf(l_spec, sizeof(l_spec), "dka100,%s", l_img);
	$ASCLEN(&s_cfg.unit[0]) = (unsigned char) strlen(l_spec);
	memcpy($ASCPTR(&s_cfg.unit[0]), l_spec, strlen(l_spec));
	$CHECK((1 & mh$mscp_init(l_port, &s_cfg)) && (l_port->nunit == 1) && (mh$bk_fd() >= 0), "ALPHA2 serves $42$DKA100, the backend started");

	memset(l_b, ' ', sizeof(l_b));
	nisca$put16(l_b + NISCA$K_SCS_MIN_CR, 2);
	nisca$put16(l_b + NISCA$K_SCS_STATUS, 1);
	memcpy(l_b + 4, "MSCP$DISK", 9);
	memcpy(l_b + 20, "VMS$DISK_CL_DRVR", 16);
	s_ntx = 0;
	s_t$scs(l_port, l_vc, l_a1b, NISCA$K_SCS_CON_REQ, 10, 0, l_b, sizeof(l_b));
	memcpy(l_b, s_b0, sizeof(s_b0));
	nisca$put16(l_b + NISCA$K_SCS_STATUS, 1);
	s_ntx = 0;
	s_t$scs(l_port, l_vc, l_a1b, NISCA$K_SCS_ACCP_RSP, 0, T$K_CONID_US, l_b, 4);
	$CHECK(l_vc->cdt[0].state == MH$K_CDT_OPEN, "the connection of DUDRIVER by the EIA, open");

	s_ntx = 0;
	s_t$mscp(l_port, l_vc, l_a1b, 0x00010001, 0x4000, MSCP$K_OP_ONLIN, 0, 0);
	s_ntx = 0;
	s_t$mscp(l_port, l_vc, l_a1b, 0x00020001, 0x4000, MSCP$K_OP_READ, 65536, 16);
	$CHECK(!s_ntx && (l_port->nhrb == 1) && (l_port->units[0].current == 1), "... a READ the disk has");

	s_t$hello(l_port, s_a9, "ALPHA9");
	l_a9 = &l_port->nodes[2];
	$CHECK((l_port->nnode == 3) && !l_a9->owner && !l_a9->vc, "ALPHA9 by an adapter of its own");
	$CHECK((1 & mh$tr_open(l_port, l_a9)) && (l_vc9 = l_a9->vc), "... a circuit of its own");
	l_vc9->pbstate = MH$K_PB_OPEN;

	l_poolsz = (size_t) MH$K_TR_NPKT * l_vc->paysz;
	l_heap = s_t$heap();
	l_chseq = l_a1b->lcl_chseq;
	s_ntx = 0;
	s_t$hello(l_port, s_ewa, "ALPHA9");
	$CHECK((l_a1->owner == l_a9) && !l_a1b->owner, "the EWA as ALPHA9: an adapter of ALPHA9 now, the EIA owns itself");
	l_n = s_t$sent(s_eia, NISCA$K_CC_CCSTART, &l_ncc);
	$CHECK((l_a1b->state == MH$K_CH_CCSTART_SENT) && (l_a1b->lcl_chseq == l_chseq + 1) && (s_ntx == 1) && (l_n == 1) && (l_ncc == 1)
		&& (nisca$get16(s_tx[0] + T$K_CC + NISCA$K_CC_LCL_CHSEQ) == l_a1b->lcl_chseq),
		"... the channel of the EIA restarted: our CCSTART to it, a new incarnation, nothing else sent");
	s_ntx = 0;
	$CHECK(!l_a1->vc && (!l_heap || (l_heap >= s_t$heap() + l_poolsz + sizeof(MH$VC))), "... the circuit of the entry freed, the packets with it");
	for ( unsigned i = l_norph = 0; i < MH$K_MAXHRB; i++ )
		l_norph += l_port->hrb[i] && l_port->hrb[i]->orphan;

	$CHECK((l_port->nhrb == 1) && (l_norph == 1) && (l_port->units[0].current == 1),
		"... its connection ended, the READ left to the disk");
	$CHECK((l_a9->vc == l_vc9) && (l_vc9->pbstate == MH$K_PB_OPEN) && !l_a9->owner && !l_a9->xch && !l_a1->xch && !l_a1b->xch,
		"... the circuit of ALPHA9 untouched, no channel points to the entry");

	mh$bk_wait(l_port, 30000);
	$CHECK(!s_ntx && !l_port->nhrb && !l_port->bufused && !l_port->units[0].current,
		"the READ comes back: freed, nothing sent, the unit free");

	/*
	**  PEDRIVER of ALPHA1 takes our CCSTART on its open channel for a
	**  restart of the path: its VERF, our VACK, the channel open again.
	**  Its START by the EIA, on the new incarnation: a new circuit on the
	**  entry of the EIA, our STACK by it; its ACK opens the path
	*/
	s_ntx = 0;
	s_t$verf(l_port, s_eia);
	l_n = s_t$sent(s_eia, NISCA$K_CC_VACK, &l_ncc);
	$CHECK((l_a1b->state == MH$K_CH_OPEN) && (s_ntx == 1) && (l_n == 1) && (l_ncc == 1), "the VERF of the EIA: our VACK, the channel open again");

	s_ntx = 0;
	s_t$path(l_port, s_start_alpha1, sizeof(s_start_alpha1), s_eia, l_a1b->lcl_chseq);
	$CHECK(l_a1b->vc && (l_a1b->vc != l_vc9) && (l_a1b->vc->pbstate == MH$K_PB_ST_REC) && (s_ntx == 1) && !memcmp(s_tx[0], s_eia, NISCA$K_SZ_MAC)
		&& !(s_tx[0][T$K_CC] & NISCA$M_CC_CCFLG),
		"... its START by the EIA: a new circuit of its own, our STACK by the EIA");
	s_t$path(l_port, s_ack_alpha1, sizeof(s_ack_alpha1), s_eia, l_a1b->lcl_chseq);
	$CHECK((l_a1b->vc->pbstate == MH$K_PB_OPEN) && !l_a1->vc && (l_a9->vc == l_vc9) && (l_vc9->pbstate == MH$K_PB_OPEN),
		"... its ACK: the path open; the circuit of ALPHA9 untouched still");

	s_t$run(l_port, MH$K_LISTEN_TMO + MH$K_TICKS_SEC, 0, 0);
	$CHECK((l_a1->state == MH$K_CH_CLOSED) && (l_a1b->state == MH$K_CH_CLOSED) && !l_a1->vc && (l_a1b->vc->pbstate == MH$K_PB_CLOSED),
		"... all the channels closed, no circuit open on either entry");

	/*
	**  The table full: the entry is taken - three entries are free to
	**  take, unheard of as long: three new nodes take them, whatever the
	**  order
	*/
	s_t$fill(l_port);
	s_t$hello(l_port, s_new3, "NEWBI3");
	s_t$hello(l_port, s_new4, "NEWBI4");
	s_t$hello(l_port, s_new5, "NEWBI5");
	$CHECK((!memcmp(l_a1->mac, s_new3, NISCA$K_SZ_MAC) || !memcmp(l_a1->mac, s_new4, NISCA$K_SZ_MAC) || !memcmp(l_a1->mac, s_new5, NISCA$K_SZ_MAC))
		&& !l_a1->vc && !l_a1->owner, "three new nodes: the entry of the EWA is taken, no circuit on it");

	/*
	**  The EWA comes back as ALPHA8, a node not known, while ALPHA1 has
	**  its EIA and a third adapter, the EIB: the entry owns itself, the
	**  circuit has no channel either - it goes too.  The EIA and the EIB
	**  are let go, still one node: the EIA owns the EIB.  Both channels
	**  are restarted; the START by the EIB opens the circuit of the EIA
	*/
	s_t$setup(l_port);
	l_a1 = &l_port->nodes[0];
	l_a1b = &l_port->nodes[1];
	l_vc = l_a1->vc;
	s_t$via(l_port, s_ccstart_alpha1, sizeof(s_ccstart_alpha1), s_eib, 8100);
	s_t$via(l_port, s_vack_alpha1, sizeof(s_vack_alpha1), s_eib, 8100);
	l_a1c = &l_port->nodes[2];
	$CHECK((l_port->nnode == 3) && (l_a1c->owner == l_a1) && (l_a1c->state == MH$K_CH_OPEN), "the EIB of ALPHA1: a third adapter, open");

	s_ntx = 0;
	s_t$hello(l_port, s_ewa, "ALPHA8");
	$CHECK(!l_a1->owner && !l_a1b->owner && (l_a1c->owner == l_a1b) && !l_a1->vc && !l_a1b->vc && !l_a1c->vc,
		"the EWA as ALPHA8: a node of its own, the circuit freed; the EIA owns itself and the EIB");
	l_n = s_t$sent(s_eia, NISCA$K_CC_CCSTART, &l_ncc);
	$CHECK((l_a1b->state == MH$K_CH_CCSTART_SENT) && (l_n == 1) && (l_ncc == 1), "... the channel of the EIA restarted");
	l_n = s_t$sent(s_eib, NISCA$K_CC_CCSTART, &l_ncc);
	$CHECK((l_a1c->state == MH$K_CH_CCSTART_SENT) && (l_n == 1) && (l_ncc == 1) && (s_ntx == 2), "... and the one of the EIB, nothing else sent");

	s_t$verf(l_port, s_eia);
	s_t$verf(l_port, s_eib);
	s_ntx = 0;
	s_t$path(l_port, s_start_alpha1, sizeof(s_start_alpha1), s_eib, l_a1c->lcl_chseq);
	$CHECK((l_a1b->state == MH$K_CH_OPEN) && (l_a1c->state == MH$K_CH_OPEN) && l_a1b->vc && (l_a1b->vc->pbstate == MH$K_PB_ST_REC) && !l_a1c->vc
		&& (s_ntx == 1), "... both open again; the START by the EIB: the circuit of the EIA, our STACK");

	unlink(l_img);
	}
	}

	/*
	**  A SOLICIT_SRV by the EWA - ALPHA1 boots, its loader on the EWA - for
	**  a disk of the server: the channel of the EIA, left open, is closed
	*/
	s_t$setup(l_port);
	l_a1 = &l_port->nodes[0];
	l_a1b = &l_port->nodes[1];

	{
	static	MH$CFG	s_cfg;
	char		l_img [] = "t_mchan_XXXXXX", l_spec [64];
	uint8_t		l_f [sizeof(s_hello_alpha1)], *l_cc = l_f + T$K_CC;
	int		l_fd = mkstemp(l_img);

	$CHECK((l_fd >= 0) && !ftruncate(l_fd, 1024 * 1024), "a disk of 1 MB");
	close(l_fd);
	s_cfg.alloclass = 42;
	snprintf(l_spec, sizeof(l_spec), "dka100,%s", l_img);
	$ASCLEN(&s_cfg.unit[0]) = (unsigned char) strlen(l_spec);
	memcpy($ASCPTR(&s_cfg.unit[0]), l_spec, strlen(l_spec));
	$CHECK((1 & mh$mscp_init(l_port, &s_cfg)) && (l_port->nunit == 1), "ALPHA2 serves $42$DKA100");

	memcpy(l_f, s_hello_alpha1, sizeof(l_f));
	l_cc[NISCA$K_CC_MSG] = (uint8_t) ((l_cc[NISCA$K_CC_MSG] & ~NISCA$M_CC_TYPE) | NISCA$K_CC_SOLICIT_SRV | NISCA$M_CC_AUTHORIZE);
	memcpy(l_cc + NISCA$K_CC_AUTHORIZE, l_port->auth, MH$K_SZ_AUTH);
	l_cc[NISCA$K_CC_SERVICE] = 12;
	memcpy(l_cc + NISCA$K_CC_SERVICE + 1, "_$42$DKA100:", 12);

	$CHECK(l_a1b->state == MH$K_CH_OPEN, "the EIA open before the boot");
	mh$cc_input(l_port, l_f, sizeof(l_f));
	$CHECK((l_a1b->state == MH$K_CH_CLOSED) && l_a1->boot, "SOLICIT_SRV by the EWA: the EIA is closed, the EWA boots");
	$CHECK((mh$cc_bufsz(l_port, l_a1) < 8100), "... no block in 8100 for the loader");

	unlink(l_img);
	}

	mh$tr_closeall(l_port);

	printf("T_MCHAN: %d check(s), %d failed\n", s_checks, s_fails);

	return	s_fails ? 1 : 0;
}
