#ifndef	__MHDEF$H__
#define	__MHDEF$H__	1

/*
**++
**
**  FACILITY:	MSCPHUB - MSCP disk server for OpenVMS nodes, over NISCA
**
**  MODULE:	mh_def.h
**
**  ABSTRACT:	Public definitions shared by the modules of the MSCPHUB
**		facility: the condition values, the configuration, the
**		context of the LAN port and of the nodes seen on it, and the
**		prototypes of the MH$ routines.
**
**  DESCRIPTION: The server is one process; the protocol, from the LAN
**		frame up to MSCP, runs in one thread on an EPOLL loop
**		(MSCPHUB.C), the way PEDRIVER runs in one fork thread per
**		port.  The layers, bottom up:
**
**		    MHLAN  - the AF_PACKET socket: frames in and out
**		    MHMSCP - the MSCP server: the commands, the units, the hosts
**		    MHBK   - the backend: the I/O of the units, by io_uring
**		    MHSCS  - SCS: the connections, credits, SCS$DIRECTORY
**		    MHBLK  - PPC block transfers: SNT_DAT, REQ_DAT, RET_DAT
**		    MHPPD  - PPD: the START/STACK/ACK handshake, HOSTSHUT
**		    MHTR   - NISCA transport: the virtual circuit
**		    MHCC   - NISCA channel control: HELLO, the nodes seen,
**			     the channel state machine
**		    MHUTL  - the message catalogue, VMS time, conversions
**
**		The server announces itself, listens, and refuses to run when
**		its identity clashes with a node already on the LAN.  The
**		channel to every node is opened by the CCSTART/VERF/VACK
**		handshake and kept by HELLO; over it go the virtual circuit and
**		the path of SCS (START/STACK/ACK), the SCS connections to
**		SCS$DIRECTORY and MSCP$DISK, and the data of the units over the
**		block transfers of PPC.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  17-OCT-2026
**
**  MODIFICATION HISTORY:
**
**		20-OCT-2026	RRL	X01-10 : Initial public version.
**		20-OCT-2026	RRL	X01-12 : the first and the last sector of an RMW
**						are read at once.
**		20-OCT-2026	RRL	X01-12 : MISALIGN - a block device that does not
**						start on a physical sector.
**		20-OCT-2026	RRL	X01-13 : PIPE_QUOTA and the window 16; the counters of the
**						sectors an RMW reads.
**		20-OCT-2026	RRL	X01-14 : BKSTATS: a model of a cache of the last 2, 16, 128,
**						512 sectors written.
**		20-OCT-2026	RRL	X01-14 : a cache of the 128 sectors last written: an RMW
**						reads only the edges it does not find there.
**		21-OCT-2026	RRL	X01-15 : ZERO of a file up to 1 MB: zeros written, not
**						fallocate (unwritten extents); BKSTATS counts ZERO.
**		21-OCT-2026	RRL	X01-15 : a file O_DIRECT if it can (NODIRECT if not).
**		22-OCT-2026	RRL	X01-16 : the backend is io_uring, not threads (the comment).
**		22-OCT-2026	RRL	X01-17 : the statistics block for MHMON; its messages.
**		24-OCT-2026	RRL	X01-20 : jumbo frames: the buffers of a frame up to an MTU of 9000,
**						the packets of a circuit sized by the MTU; JUMBO;
**						the receive buffer of the socket for them, RCVBUF.
**		25-OCT-2026	RRL	X01-21 : the system disk of a satellite: SOLICIT_SRV, SOLICIT_DLY,
**						the START of the server on the path of a boot driver; SOLICIT.
**		25-OCT-2026	RRL	X01-22 : the MOP server of a satellite (MHMOP) and the reader of
**						its system disk (MHODS); SATCFG, MOPVOL, MOPLOAD, MOPFAIL,
**						MOPSTATS.
**		26-OCT-2026	RRL	X01-23 : MH$NODE: OWNER and XCH, $MHOWNER; MH$VC: NOFIT.
**		24-NOV-2026	CLD	X.01-25 : the BOOTP and TFTP server of the I64 satellites
**					(MHTFTP): IP= of /SATELLITEn, /IPADDRESS, /GATEWAY,
**					MH$TFTPXFER, the IP sockets of the port; the record
**					attributes and the access of a file of MHODS; SATIPCFG,
**					IPCFG, BOOTP, TFTPLOAD, TFTPFAIL, TFTPSTATS.
**		26-NOV-2026	RRL	X.01-25ECO03 : MH$MOPSAT: HOLDHELLO; MH$K_HOLD_HELLO.
**		29-NOV-2026	RRL	X.01-25ECO04 : the parsers of the texts, by the $SCAN_FAO of
**					StarLet 1.9.1, out of their modules so that T_SCAN reaches
**					them: mh$hms, mh$scanerr (MHUTL), mh$mop_mac, mh$mop_ip,
**					mh$mop_size (MHMOP), mh$mscp_name, mh$mscp_media,
**					mh$mscp_sector (MHMSCP), mh$tftp_ipaddr, mh$tftp_optval
**					(MHTFTP), mh$mbus_port (MHMBUS).
**		29-NOV-2026	RRL	X.01-25ECO05 : mh$tr_close, mh$tr_closeall (MHTR).
**
**--
*/

#ifndef	__MODULE__
#define	__MODULE__	"MHDEF"
#endif

#ifndef	__IDENT__
#define	__IDENT__	"X.01-25"
#endif

#ifndef	__REV__
#define	__REV__		"1.25.0"
#endif

#ifndef	__FAC__
#define	__FAC__		"MSCPHUB"
#endif

#include	<stdint.h>
#include	<stddef.h>

#include	"utility_routines.h"
#include	"starlet.h"

#include	"nisca.h"

#ifdef	__cplusplus
extern "C" {
#endif

/*
**  Facility number, see $DEFFAC/$DEFMSG/$DEFSEV in UTILITY_ROUTINES.H.
*/
#define	MH$K_FACNO		0x0121

#define	$MHSTS(msg, sev)	( $DEFFAC(MH$K_FACNO) | $DEFMSG(msg) | $DEFSEV(sev) )

enum	{
	MH$K_MSG_NORMAL		= 1,		/* Normal successful completion		*/
	MH$K_MSG_STARTUP,			/* Who we are, where			*/
	MH$K_MSG_LISTEN,			/* Silent period before the first HELLO	*/
	MH$K_MSG_ANNOUNCE,			/* The first HELLO is going out		*/
	MH$K_MSG_SHUTDOWN,			/* Stopped by a signal			*/
	MH$K_MSG_NOPARAM,			/* A mandatory parameter is missing	*/
	MH$K_MSG_IVPARAM,			/* Illegal value of a parameter		*/
	MH$K_MSG_SYSERR,			/* A system service failed		*/
	MH$K_MSG_NEWNODE,			/* A node seen on the LAN for the first time	*/
	MH$K_MSG_IDCLASH,			/* A node uses our system ID low word	*/
	MH$K_MSG_NAMECLASH,			/* A node uses our SCSNODE		*/
	MH$K_MSG_MANYNODES,			/* The table of the nodes is full	*/
	MH$K_MSG_STATS,				/* Counters, on SIGUSR1			*/
	MH$K_MSG_NOTOPIC,			/* /HELP names a topic the library has not	*/
	MH$K_MSG_CHOPEN,			/* The channel to a node is open		*/
	MH$K_MSG_CHCLOSE,			/* The channel to a node is closed		*/
	MH$K_MSG_AUTHFAIL,			/* A CC message with a wrong password		*/
	MH$K_MSG_VCOPEN,			/* The virtual circuit to a node is open	*/
	MH$K_MSG_VCCLOSE,			/* ... is closed				*/
	MH$K_MSG_TRSTATS,			/* Counters of the transport, on SIGUSR1	*/
	MH$K_MSG_CONOPEN,			/* An SCS connection is open			*/
	MH$K_MSG_CONCLOSE,			/* ... is closed				*/
	MH$K_MSG_UNITCFG,			/* A unit is served				*/
	MH$K_MSG_MSCPERR,			/* An END that could crash the client is held	*/
	MH$K_MSG_IOERR,				/* The backend failed a command			*/
	MH$K_MSG_BLKERR,			/* A block transfer chunk that matches nothing	*/
	MH$K_MSG_BLKSTATS,			/* Counters of the block transfers, on SIGUSR1	*/
	MH$K_MSG_UNSAFE,			/* /UNSAFE: no fdatasync			*/
	MH$K_MSG_MSCPSTATS,			/* Commands in progress, buffers, on SIGUSR1	*/
	MH$K_MSG_UNITSTATS,			/* Counters of a unit, on SIGUSR1		*/
	MH$K_MSG_BKSTATS,			/* ... of its device: RMW, ranges, group commit	*/
	MH$K_MSG_IOSTUCK,			/* A request is long in the backend		*/
	MH$K_MSG_DEVBUSY,			/* A block device is in use by someone else	*/
	MH$K_MSG_NODESTATS,			/* A node: its channel, circuit, connections	*/
	MH$K_MSG_UPTIME,			/* How long the server has run, on SIGUSR1	*/
	MH$K_MSG_ACKSTATS,			/* The ACKs sent, by why they went, on SIGUSR1	*/
	MH$K_MSG_LATSTATS,			/* The time of the commands of a unit, on SIGUSR1	*/
	MH$K_MSG_MISALIGN,			/* A block device starts inside a physical sector	*/
	MH$K_MSG_NODIRECT,			/* A file is served through the page cache	*/
	MH$K_MSG_NOSTAT,			/* The statistics block cannot be made		*/
	MH$K_MSG_NOSERVER,			/* MHMON: no server runs			*/
	MH$K_MSG_STATVERS,			/* MHMON: a block of another version		*/
	MH$K_MSG_MANYSERVERS,			/* MHMON: several servers, /NODE is needed	*/
	MH$K_MSG_RECORD,			/* MHMON: recording to a T4 file		*/
	MH$K_MSG_MODBUS,			/* The counters are served over Modbus/TCP	*/
	MH$K_MSG_MBUSERR,			/* ... cannot be				*/
	MH$K_MSG_JUMBO,				/* The LAN takes frames longer than 1500	*/
	MH$K_MSG_RCVBUF,			/* The socket holds fewer jumbo frames than asked	*/
	MH$K_MSG_SOLICIT,			/* A booting satellite asks for its system disk	*/
	MH$K_MSG_SATCFG,			/* A satellite is loaded by our MOP server	*/
	MH$K_MSG_MOPVOL,			/* ... asks for its system: we volunteer	*/
	MH$K_MSG_MOPLOAD,			/* ... is loaded				*/
	MH$K_MSG_MOPFAIL,			/* ... is not					*/
	MH$K_MSG_MOPSTATS,			/* The counters of a satellite, on SIGUSR1	*/
	MH$K_MSG_SATIPCFG,			/* A satellite is loaded by our BOOTP and TFTP	*/
	MH$K_MSG_IPCFG,				/* ... from this address			*/
	MH$K_MSG_BOOTP,				/* ... is given its address and its boot file	*/
	MH$K_MSG_TFTPLOAD,			/* ... has read its files			*/
	MH$K_MSG_TFTPFAIL,			/* ... asks for what it is not given		*/
	MH$K_MSG_TFTPSTATS,			/* The counters of it, on SIGUSR1		*/

	MH$K_MSG_MAX				/* End-Of-List				*/
	};

#define	MH$_NORMAL		$MHSTS(MH$K_MSG_NORMAL,		STS$K_SUCCESS)
#define	MH$_STARTUP		$MHSTS(MH$K_MSG_STARTUP,	STS$K_INFO)
#define	MH$_LISTEN		$MHSTS(MH$K_MSG_LISTEN,		STS$K_INFO)
#define	MH$_ANNOUNCE		$MHSTS(MH$K_MSG_ANNOUNCE,	STS$K_INFO)
#define	MH$_SHUTDOWN		$MHSTS(MH$K_MSG_SHUTDOWN,	STS$K_INFO)
#define	MH$_NOPARAM		$MHSTS(MH$K_MSG_NOPARAM,	STS$K_FATAL)
#define	MH$_IVPARAM		$MHSTS(MH$K_MSG_IVPARAM,	STS$K_FATAL)
#define	MH$_SYSERR		$MHSTS(MH$K_MSG_SYSERR,		STS$K_FATAL)
#define	MH$_NEWNODE		$MHSTS(MH$K_MSG_NEWNODE,	STS$K_INFO)
#define	MH$_IDCLASH		$MHSTS(MH$K_MSG_IDCLASH,	STS$K_FATAL)
#define	MH$_NAMECLASH		$MHSTS(MH$K_MSG_NAMECLASH,	STS$K_FATAL)
#define	MH$_MANYNODES		$MHSTS(MH$K_MSG_MANYNODES,	STS$K_WARN)
#define	MH$_STATS		$MHSTS(MH$K_MSG_STATS,		STS$K_INFO)
#define	MH$_NOTOPIC		$MHSTS(MH$K_MSG_NOTOPIC,	STS$K_ERROR)
#define	MH$_CHOPEN		$MHSTS(MH$K_MSG_CHOPEN,		STS$K_INFO)
#define	MH$_CHCLOSE		$MHSTS(MH$K_MSG_CHCLOSE,	STS$K_WARN)
#define	MH$_AUTHFAIL		$MHSTS(MH$K_MSG_AUTHFAIL,	STS$K_WARN)
#define	MH$_VCOPEN		$MHSTS(MH$K_MSG_VCOPEN,		STS$K_INFO)
#define	MH$_VCCLOSE		$MHSTS(MH$K_MSG_VCCLOSE,	STS$K_WARN)
#define	MH$_TRSTATS		$MHSTS(MH$K_MSG_TRSTATS,	STS$K_INFO)
#define	MH$_CONOPEN		$MHSTS(MH$K_MSG_CONOPEN,	STS$K_INFO)
#define	MH$_CONCLOSE		$MHSTS(MH$K_MSG_CONCLOSE,	STS$K_INFO)
#define	MH$_UNITCFG		$MHSTS(MH$K_MSG_UNITCFG,	STS$K_INFO)
#define	MH$_MSCPERR		$MHSTS(MH$K_MSG_MSCPERR,	STS$K_ERROR)
#define	MH$_IOERR		$MHSTS(MH$K_MSG_IOERR,		STS$K_ERROR)
#define	MH$_BLKERR		$MHSTS(MH$K_MSG_BLKERR,		STS$K_WARN)
#define	MH$_BLKSTATS		$MHSTS(MH$K_MSG_BLKSTATS,	STS$K_INFO)
#define	MH$_UNSAFE		$MHSTS(MH$K_MSG_UNSAFE,		STS$K_WARN)
#define	MH$_MSCPSTATS		$MHSTS(MH$K_MSG_MSCPSTATS,	STS$K_INFO)
#define	MH$_UNITSTATS		$MHSTS(MH$K_MSG_UNITSTATS,	STS$K_INFO)
#define	MH$_BKSTATS		$MHSTS(MH$K_MSG_BKSTATS,	STS$K_INFO)
#define	MH$_IOSTUCK		$MHSTS(MH$K_MSG_IOSTUCK,	STS$K_WARN)
#define	MH$_DEVBUSY		$MHSTS(MH$K_MSG_DEVBUSY,	STS$K_FATAL)
#define	MH$_NODESTATS		$MHSTS(MH$K_MSG_NODESTATS,	STS$K_INFO)
#define	MH$_UPTIME		$MHSTS(MH$K_MSG_UPTIME,		STS$K_INFO)
#define	MH$_ACKSTATS		$MHSTS(MH$K_MSG_ACKSTATS,	STS$K_INFO)
#define	MH$_LATSTATS		$MHSTS(MH$K_MSG_LATSTATS,	STS$K_INFO)
#define	MH$_MISALIGN		$MHSTS(MH$K_MSG_MISALIGN,	STS$K_WARN)
#define	MH$_NODIRECT		$MHSTS(MH$K_MSG_NODIRECT,	STS$K_INFO)
#define	MH$_NOSTAT		$MHSTS(MH$K_MSG_NOSTAT,		STS$K_WARN)
#define	MH$_NOSERVER		$MHSTS(MH$K_MSG_NOSERVER,	STS$K_ERROR)
#define	MH$_STATVERS		$MHSTS(MH$K_MSG_STATVERS,	STS$K_ERROR)
#define	MH$_MANYSERVERS		$MHSTS(MH$K_MSG_MANYSERVERS,	STS$K_ERROR)
#define	MH$_RECORD		$MHSTS(MH$K_MSG_RECORD,		STS$K_INFO)
#define	MH$_MODBUS		$MHSTS(MH$K_MSG_MODBUS,		STS$K_INFO)
#define	MH$_MBUSERR		$MHSTS(MH$K_MSG_MBUSERR,	STS$K_WARN)
#define	MH$_JUMBO		$MHSTS(MH$K_MSG_JUMBO,		STS$K_INFO)
#define	MH$_RCVBUF		$MHSTS(MH$K_MSG_RCVBUF,		STS$K_WARN)
#define	MH$_SOLICIT		$MHSTS(MH$K_MSG_SOLICIT,	STS$K_INFO)
#define	MH$_SATCFG		$MHSTS(MH$K_MSG_SATCFG,		STS$K_INFO)
#define	MH$_MOPVOL		$MHSTS(MH$K_MSG_MOPVOL,		STS$K_INFO)
#define	MH$_MOPLOAD		$MHSTS(MH$K_MSG_MOPLOAD,	STS$K_INFO)
#define	MH$_MOPFAIL		$MHSTS(MH$K_MSG_MOPFAIL,	STS$K_WARN)
#define	MH$_MOPSTATS		$MHSTS(MH$K_MSG_MOPSTATS,	STS$K_INFO)
#define	MH$_SATIPCFG		$MHSTS(MH$K_MSG_SATIPCFG,	STS$K_INFO)
#define	MH$_IPCFG		$MHSTS(MH$K_MSG_IPCFG,		STS$K_INFO)
#define	MH$_BOOTP		$MHSTS(MH$K_MSG_BOOTP,		STS$K_INFO)
#define	MH$_TFTPLOAD		$MHSTS(MH$K_MSG_TFTPLOAD,	STS$K_INFO)
#define	MH$_TFTPFAIL		$MHSTS(MH$K_MSG_TFTPFAIL,	STS$K_WARN)
#define	MH$_TFTPSTATS		$MHSTS(MH$K_MSG_TFTPSTATS,	STS$K_INFO)

/*
**  Sizes, limits and the timing of the protocol
*/
#define	MH$K_SZ_SCSNODE		8		/* SCSNODE as PPD START carries it, blank-padded	*/
#define	MH$K_SZ_AUTH		8		/* The cluster password hash			*/
#define	MH$K_SZ_IFNAME		16
#define	MH$K_MAXNODE		64		/* Nodes remembered from their HELLO		*/

#define	MH$K_TICK_MS		20		/* The TR tick, NISCA$C_TICKS_PER_SEC = 50	*/
#define	MH$K_TICKS_SEC		(1000 / MH$K_TICK_MS)
#define	MH$K_HELLO_MIN		76		/* HELLO every 1.52 ... 3 s, in ticks		*/
#define	MH$K_HELLO_MAX		150
#define	MH$K_DEF_LISTEN		4		/* Seconds of silence before the first HELLO:	*/
						/* longer than one HELLO interval of a VMS node	*/
#define	MH$K_LISTEN_TMO		(8 * MH$K_TICKS_SEC)	/* An open channel unheard of this long is closed	*/
#define	MH$K_HS_TMO		(5 * MH$K_TICKS_SEC)	/* The handshake of a channel must end in this	*/
#define	MH$K_DLY_MIN		25		/* HELLO of a new node to our CCSTART: 0.5 ... 2 s	*/
#define	MH$K_DLY_MAX		100
#define	MH$K_SOL_DLY_MAX	25		/* SOLICIT_SRV to our VERF: 0 ... 0.5 s		*/
#define	MH$K_SOL_QUIET		(60 * MH$K_TICKS_SEC)	/* A SOLICIT_SRV after this long is a new boot	*/
#define	MH$K_HOLD_HELLO		(30 * MH$K_TICKS_SEC)	/* Loader to SOLICIT_SRV: our HELLO held at most	*/
#define	MH$K_BOOT_LSTN_TMO	(30 * MH$K_TICKS_SEC)	/* ... of a boot driver: SYSBOOT> can be quiet	*/
#define	MH$K_PPD_START_TMO	(1 * MH$K_TICKS_SEC)	/* Our START again until the STACK comes	*/

#define	MH$K_LAN_OVHD		72		/* PEDRIVER: data field = DLL size - 72		*/
#define	MH$K_LAN_ETHMTU		1500		/* An Ethernet without jumbo frames		*/
#define	MH$K_LAN_MAXMTU		9000		/* Jumbo frames: a larger MTU is held to it	*/
#define	MH$K_LAN_RCVBUF		(2 * 1024 * 1024)	/* SO_RCVBUF with jumbo frames; the kernel doubles it	*/
#define	MH$K_SZ_MAXDATA		(MH$K_LAN_MAXMTU - NISCA$K_SZ_PAD)	/* DX header onwards, at most	*/
#define	MH$K_SZ_FRAME		(NISCA$K_SZ_LANHDR + MH$K_SZ_MAXDATA)	/* A frame, at most		*/
#define	MH$K_PIPE_QUOTA		16		/* What a node may send us unacknowledged	*/

/*
**  The transport
*/
#define	MH$K_TR_WINDOW		16		/* Our transmit window at most			*/
#define	MH$K_TR_RCVCACHE	32		/* Receive cache: HSR+2 ... HSR+32		*/
#define	MH$K_TR_XMTQ		64		/* Messages waiting for the window; the chunks	*/
						/* of a block transfer are made when it opens	*/
#define	MH$K_TR_RTO		25		/* 500 ms: first retransmission timeout		*/
#define	MH$K_TR_RTO_MAX		150		/* 3 s, NISCA$C_MAX_SEQ_TMO			*/
#define	MH$K_TR_MAXREXMT	30		/* Timeouts of the head in a row to give up	*/
#define	MH$K_TR_ACKBATCH	4		/* /ACK=HOLD: packets taken that are ACKed at once	*/
#define	MH$K_SZ_TRPAY		(MH$K_SZ_MAXDATA - NISCA$K_SZ_DX - NISCA$K_TR_LEN_V15)	/* PPC opcode onwards, at most	*/
#define	MH$K_TR_NPKT		(MH$K_TR_WINDOW + MH$K_TR_XMTQ + MH$K_TR_RCVCACHE)	/* Packets of a circuit		*/

/*
**  PPD START/STACK of the server.  SWTYPE is not 'VMS ':
**  a VMS node keeps its connection manager and its watchdog off us.
*/
#define	MH$K_PPD_MAXDG		576
#define	MH$K_PPD_MAXMSG		216
#define	MH$T_PPD_SWTYPE		"MSCH"
#define	MH$T_PPD_SWVERS		"X010"
#define	MH$T_PPD_HWTYPE		"LNX "

/*
**  SCS: the connections of a circuit
*/
#define	MH$K_MAXCDT		8		/* Connections on one circuit			*/
#define	MH$K_SZ_APPL		64		/* An application message we queue: END, answer	*/
#define	MH$K_CDT_XMTQ		16		/* ... waiting for a send credit		*/
#define	MH$K_DIR_CREDITS	8		/* SCS$DIRECTORY, as VMS			*/
#define	MH$K_MSCP_CREDITS	16		/* MSCP$DISK: the default			*/
#define	MH$K_MSCP_MAXCRED	64		/* ... /CREDITS at most				*/

/*
**  The MSCP server
*/
#define	MH$K_MAXUNIT		8		/* /UNIT0 ... /UNIT7				*/

/*
**  The MOP server of the satellites: the load of the primary bootstrap
**  of an Alpha (APB.EXE) and of its parameters
*/
#define	MH$K_MAXSAT		8		/* /SATELLITE0 ... /SATELLITE7			*/
#define	MH$K_MOP_ETHERTYPE	0x6001		/* MOP V3, and the PID of the SNAP of V4	*/
#define	MH$K_MOP_DEFSIZE	1482		/* Octets of an image in a MEMORY LOAD		*/
#define	MH$K_MOP_MINSIZE	246
#define	MH$K_MOP_MSGSZ		1536		/* A MOP message at most			*/
#define	MH$K_MOP_FRAMESZ	(22 + MH$K_MOP_MSGSZ)	/* ... in a frame of V4			*/
#define	MH$K_MOP_RETRY		(1 * MH$K_TICKS_SEC)	/* The last message again, unanswered	*/
#define	MH$K_MOP_TMO		(60 * MH$K_TICKS_SEC)	/* A load the console has left is ended	*/
#define	MH$K_MOP_FRESH		(60 * MH$K_TICKS_SEC)	/* An image read longer ago is read again	*/
#define	MH$K_MOP_FAILLOG	(60 * MH$K_TICKS_SEC)	/* The same MOPFAIL not more often		*/
#define	MH$K_MOP_MAXIMG		(16 * 1024 * 1024)	/* The section of an image at most		*/

enum	{
	MH$K_MOP_V3	= 0,			/* Ethernet, 60-01, the length word		*/
	MH$K_MOP_V4,				/* IEEE 802.3, SNAP 08-00-2B-60-01		*/
	MH$K_MOP_NFMT
	};

enum	{
	MH$K_MOP_IDLE	= 0,
	MH$K_MOP_VOLUNTEER,			/* ASSISTANCE VOLUNTEER sent, the image ready	*/
	MH$K_MOP_IMAGE,				/* MEMORY LOADs of the image			*/
	MH$K_MOP_PARAM,				/* ... of the parameters, after it		*/
	MH$K_MOP_XFER,				/* PARAMETER LOAD with TRANSFER ADDRESS		*/
	MH$K_MOP_NSTATE
	};

typedef struct mh_mopsat_t {
	uint8_t		mac [NISCA$K_SZ_MAC];	/* Its adapter: only known ones are answered	*/
	unsigned	unit;			/* The unit of its system disk			*/
	char		root [40];		/* SYS10, ASCIZ					*/
	uint32_t	ip;			/* IP=: an I64 satellite, BOOTP and TFTP; 0 - MOP	*/
	unsigned	size;			/* Octets of the image in a MEMORY LOAD		*/
	char		name [NISCA$K_SZ_NODENAME + 3];	/* SCSNODE of its PAR, ASCIZ; the MAC till then	*/

	/*
	**  The load: the section of APB.EXE, the parameters that follow it, where
	**  the console is in them; the message last sent, to send again
	*/
	int		state;			/* MH$K_MOP_*					*/
	unsigned	fmt;			/* ... in the format the console asked in	*/
	uint8_t *	img;
	uint32_t	imglen;
	uint8_t		lapl [256];		/* The parameters of a satellite: the LAPL	*/
	unsigned	lapllen;
	uint8_t		scsnode [8];		/* ... of its PAR: SCSNODE, blank-padded	*/
	uint8_t		scsid [2];		/* ... SCSSYSTEMID, the low word		*/
	uint64_t	ready;			/* Tick the image and the LAPL were made	*/
	uint8_t		loadnum;		/* Of the message last sent			*/
	uint32_t	offset;			/* Octets of the image before it		*/
	unsigned	curlen;			/* ... in it					*/
	uint8_t		frame [MH$K_MOP_FRAMESZ];
	unsigned	framelen;
	uint64_t	due;			/* Tick to send it again, 0 - none		*/
	uint64_t	heard;			/* Tick of the last message of the console	*/
	uint64_t	begun;			/* ... of the start of the load			*/
	uint64_t	faillog;		/* ... of the last MOPFAIL			*/
	uint32_t	nmsg, nrexmt;		/* Of this load					*/

	uint32_t	loads, fails;
	uint64_t	tx, rexmt;

	/*
	**  BOOTP and TFTP (IP=): all the boots; this boot, told when its
	**  TFTP is quiet
	*/
	uint32_t	bootps, tfiles, tmiss, tfails;
	uint64_t	toctets, trexmt, tfaillog;
	uint64_t	bbegun, bheard;		/* Ticks of its first and its last TFTP, 0 - none	*/
	uint32_t	bfiles, bmiss;
	uint64_t	boctets;

	/*
	**  From the end of its secondary loader (IPB.EXE by TFTP, APB.EXE by
	**  MOP) to its first SOLICIT_SRV the HELLO of the server is held (MHCC)
	*/
	uint64_t	holdhello;		/* Tick the hold ends, 0 - none			*/
} MH$MOPSAT;

/*
**  The BOOTP and TFTP server of the I64 satellites (MHTFTP): IPv4 and UDP
**  of its own on the adapter of the port, by AF_PACKET as MOP
*/
#define	MH$K_ETH_IP		0x0800
#define	MH$K_ETH_ARP		0x0806
#define	MH$K_BOOTPS		67
#define	MH$K_BOOTPC		68
#define	MH$K_TFTP_PORT		69
#define	MH$K_TFTP_PORT0		49152		/* Our ports of the transfers: 49152 - 65535	*/
#define	MH$K_TFTP_NPORT		16384
#define	MH$K_TFTP_MAXXFER	8		/* Transfers at once, all the satellites	*/
#define	MH$K_TFTP_DEFBLK	512		/* With no blksize				*/
#define	MH$K_TFTP_MAXBLK	8192		/* ... at most, and what a frame holds		*/
#define	MH$K_TFTP_RETRY		(1 * MH$K_TICKS_SEC)	/* A packet again, unacknowledged	*/
#define	MH$K_TFTP_TRIES		5		/* ... so many times, then the transfer is cut	*/
#define	MH$K_TFTP_QUIET		(10 * MH$K_TICKS_SEC)	/* A boot is told when TFTP is quiet so long	*/
#define	MH$K_TFTP_MAXFILE	(64 * 1024 * 1024)	/* A file at most			*/
#define	MH$K_TFTP_NAMESZ	256		/* The name of a file a satellite asks for	*/

enum	{
	MH$K_IP_IP	= 0,			/* The sockets: IPv4, ARP			*/
	MH$K_IP_ARP,
	MH$K_IP_NSOCK
	};

typedef struct mh_tftpxfer_t {
	int		busy;
	unsigned	sat;			/* Of the satellite of the port			*/
	uint8_t		mac [NISCA$K_SZ_MAC];	/* The client: its adapter, its address, its port	*/
	uint32_t	ip;
	uint16_t	cport;
	uint16_t	sport;			/* Ours						*/
	uint8_t *	data;			/* The file, read whole				*/
	uint64_t	len;
	unsigned	blksize;
	uint32_t	block;			/* The one sent: 0 - the OACK; the wire has the low 16 bits	*/
	unsigned	timeout;		/* Ticks before a packet goes again		*/
	unsigned	tries;
	uint64_t	due;			/* Tick it goes again				*/
	uint64_t	heard;			/* Tick of the last packet of the client	*/
	uint32_t	resent;
	char		oack [64];		/* The options taken: name, value, each ASCIZ	*/
	unsigned	oacklen;
	char		file [MH$K_TFTP_NAMESZ];
} MH$TFTPXFER;
#define	MH$K_MAXHOST		256		/* Host numbers of the connections		*/
#define	MH$K_MSCP_CNT_TMO	20		/* Controller timeout, s: the GUS of the client	*/
#define	MH$K_MSCP_MAXBCNT	0x20000		/* 128 KB, MAXBCNT and DMAXBCNT			*/
#define	MH$K_MSCP_LOAD		340		/* LOAD_AVAIL, as a VMS server of MSCP_LOAD 1	*/
#define	MH$K_MEDIA_RZ29		0x22E5A01DU	/* MEDIA_ID: D0 D1 = D K, RZ 29			*/
#define	MH$K_MEDIA_RRD42	0x22E5222AU	/* ... RRD 42, the CD-ROM of a unit RO		*/
#define	MH$K_MAXHRB		512		/* Commands in progress, all the hosts		*/
#define	MH$K_BUFPOOL		(16 * 1024 * 1024)	/* Data buffers at most; more wait (BUF_WAIT)	*/
#define	MH$K_BK_RING		1024		/* Entries of the io_uring			*/
#define	MH$K_BK_STUCK		15		/* s: a request longer in the backend - IOSTUCK	*/
#define	MH$K_BK_ZEROSZ		65536		/* Zeros written a piece at a time		*/
#define	MH$K_BK_ZFILLMAX	(1024 * 1024)	/* A ZERO of a file up to it: zeros written	*/

/*
**  What the CC messages of the server carry
*/
#define	MH$K_CC_MAINT		0x80000008U
#define	MH$K_CC_PORT_FCN	0x83FF0180U
#define	MH$K_CC_STA_INFO	0x00000400U
#define	MH$K_CC_MINOR		3		/* CC V1.3, as NISCA_BTDRIVER			*/
#define	MH$K_CC_HWTYPE		1		/* NODE_HW_TYPE: Alpha (display only)		*/

/*
**  The configuration, from the command line and the /CONFIG file
*/
typedef struct mh_cfg_t {
	ASC		conf;			/* /CONFIG					*/
	ASC		logfile;		/* /LOGFILE					*/
	ASC		ifname;			/* /INTERFACE					*/
	ASC		node;			/* /NODE: SCSNODE, 1 - 6 characters		*/
	ASC		auth;			/* /AUTHORIZE: the hash, 16 hex digits		*/
	int		sysid;			/* /SYSTEMID: SCSSYSTEMID, 1 - 65535 in v1	*/
	int		group;			/* /GROUP: cluster group number			*/
	int		listen;			/* /LISTEN: seconds before the first HELLO	*/
	int		passive;		/* /PASSIVE: never transmit			*/
	int		trace;			/* /TRACE					*/
	int		alloclass;		/* /ALLOCLASS: CNT_ALCS, 0 - 255		*/
	int		unsafe;			/* /UNSAFE: a WRITE ends before the data is on disk	*/
	ASC		sync;			/* /SYNC=DSYNC | GROUP | NONE			*/
	int		credits;		/* /CREDITS: of MSCP$DISK, 0 - the default	*/
	ASC		timezone;		/* /TIMEZONE=LOCAL | UTC | [+|-]hh[:mm]		*/
	ASC		ack;			/* /ACK=FLUSH | HOLD				*/
	ASC		modbus;			/* /MODBUS: [address:]port, empty - none	*/
	ASC		unit [MH$K_MAXUNIT];	/* /UNITn=name,path[,RO][,MEDIA=m][,SECTOR=n]	*/
	ASC		sat [MH$K_MAXSAT];	/* /SATELLITEn=mac,unit,root[,SIZE=n | ,IP=a.b.c.d]	*/
	ASC		ipaddr;			/* /IPADDRESS=a.b.c.d[/n]: of BOOTP and TFTP	*/
	ASC		gateway;		/* /GATEWAY=a.b.c.d: given to the satellites	*/
} MH$CFG;

/*
**  States of a channel, the subset of CH$W_STATE of PEDRIVER the server
**  goes through.  The VERF to a SOLICIT_SRV waits for the VACK in
**  CCSTART_REC, as PEDRIVER's SOLICIT_REC does; the node is marked BOOT.
*/
enum	{
	MH$K_CH_CLOSED		= 0,
	MH$K_CH_CCSTART_SENT,			/* Our CCSTART is out, a VERF is awaited	*/
	MH$K_CH_CCSTART_REC,			/* Our VERF is out, a VACK is awaited		*/
	MH$K_CH_OPEN,
	MH$K_CH_HELLO_DLY,			/* A HELLO came in, our CCSTART is due		*/
	MH$K_CH_SOLICIT_DLY,			/* A SOLICIT_SRV came in, our VERF is due	*/

	MH$K_CH_NSTATE				/* End-Of-List				*/
	};

/*
**  States of the path, PB$W_STATE: the server answers the START of a VMS
**  node; to a boot driver, which never sends START, it sends its own
*/
enum	{
	MH$K_PB_CLOSED		= 0,
	MH$K_PB_ST_REC,				/* Our STACK is out, an ACK is awaited		*/
	MH$K_PB_OPEN,
	MH$K_PB_ST_SENT,			/* Our START is out, a STACK is awaited		*/

	MH$K_PB_NSTATE				/* End-Of-List				*/
	};

/*
**  States of an SCS connection, the subset of CDT$W_STATE the server goes
**  through as the acceptor
*/
enum	{
	MH$K_CDT_FREE		= 0,
	MH$K_CDT_CON_REC,			/* CON_RSP sent, our ACCP_REQ is due		*/
	MH$K_CDT_ACCP_SENT,			/* ... sent, an ACCP_RSP is awaited		*/
	MH$K_CDT_OPEN,
	MH$K_CDT_DISC_REC,			/* The peer's DISC_REQ answered, ours is due	*/
	MH$K_CDT_DISC_MTCH,			/* Ours sent, its DISC_RSP is awaited		*/
	MH$K_CDT_DISC_ACK,			/* Ours acknowledged, the peer's DISC_REQ is awaited	*/
	MH$K_CDT_DISC_SENT,			/* We disconnect: our DISC_REQ is due		*/

	MH$K_CDT_NSTATE				/* End-Of-List				*/
	};

enum	{
	MH$K_SYSAP_DIR		= 1,		/* SCS$DIRECTORY				*/
	MH$K_SYSAP_MSCP				/* MSCP$DISK					*/
	};

typedef struct mh_applmsg_t {
	uint16_t	len;
	uint8_t		data [MH$K_SZ_APPL];
} MH$APPLMSG;

/*
**  An SCS connection: CDT
*/
typedef struct mh_cdt_t {
	int		state;			/* MH$K_CDT_*					*/
	int		sysap;			/* MH$K_SYSAP_*					*/
	uint32_t	lconid;			/* Ours: index + 1, generation in the high word	*/
	uint32_t	rconid;			/* The peer's					*/
	int32_t		sendcr;			/* Messages we may send				*/
	uint16_t	pendrec;		/* Receive credits to give back			*/
	uint16_t	minsend;		/* MIN_CR of the CON_REQ			*/
	char		rproc [17];		/* The SYSAP of the peer, ASCIZ			*/
	int		peerdisc;		/* The peer's DISC_REQ has been answered	*/

	unsigned	nq, qhead;		/* Waiting for a send credit			*/
	MH$APPLMSG	q [MH$K_CDT_XMTQ];

	/*
	**  MSCP: the host this connection is
	*/
	int		host;			/* 0 - 255, -1 - none				*/
	uint16_t	hst_flgs, hst_tmo;
	uint32_t	ncmd;			/* Commands taken				*/
} MH$CDT;

/*
**  An I/O request to the backend (MHBK): made by the protocol thread, done
**  by io_uring, given back through the eventfd of the ring - all of it in
**  the protocol thread
*/
enum	{
	MH$K_BK_READ		= 1,
	MH$K_BK_WRITE,				/* ... made durable as /SYNC says		*/
	MH$K_BK_ZERO,				/* fallocate(ZERO_RANGE), or zeros written	*/
	MH$K_BK_SYNC				/* fdatasync of a group (MHBK only)		*/
	};

/*
**  /SYNC: when a WRITE or ERASE is on the medium
*/
enum	{
	MH$K_SYNC_DSYNC		= 0,		/* Every write RWF_DSYNC, ERASE fdatasync	*/
	MH$K_SYNC_GROUP,			/* One fdatasync for the writes done meanwhile	*/
	MH$K_SYNC_NONE				/* /UNSAFE: the page cache, for tests only	*/
	};

/*
**  /ACK: when the ACK owed for the packets taken goes alone
*/
enum	{
	MH$K_ACK_FLUSH		= 0,		/* When the LAN socket is drained		*/
	MH$K_ACK_HOLD				/* With the next packet, or on the 20 ms tick	*/
	};

/*
**  Why a bare ACK has gone, for ACKSTATS
*/
enum	{
	MH$K_ACKW_RSVP		= 0,		/* The peer asked for it			*/
	MH$K_ACKW_DUP,				/* A duplicate came				*/
	MH$K_ACKW_BATCH,			/* /ACK=HOLD: MH$K_TR_ACKBATCH packets owed	*/
	MH$K_ACKW_FLUSH,			/* /ACK=FLUSH: the socket is drained		*/
	MH$K_ACKW_TICK,				/* The 20 ms tick				*/

	MH$K_ACKW_N				/* End-Of-List				*/
	};

/*
**  The time of the commands that move data, by kind, for LATSTATS: from the
**  command to its END, and the steps in the backend and in the block
**  transfers in it - what is left is the queue of the unit and the server.
**  Nanoseconds of CLOCK_MONOTONIC.
*/
enum	{
	MH$K_LAT_READ		= 0,
	MH$K_LAT_WRITE,

	MH$K_LAT_N				/* End-Of-List				*/
	};

#define	MH$K_LAT_NHIST		6		/* Under 0.1, 0.3, 1, 3, 10 ms, longer		*/

typedef struct mh_lat_t {
	uint64_t	n;			/* Commands					*/
	uint64_t	sum, max;		/* From the command to the END			*/
	uint64_t	bk, xfer;		/* ... of it in the backend, in block transfers	*/
	uint64_t	hist [MH$K_LAT_NHIST];
} MH$LAT;

/*
**  Kinds of a unit
*/
enum	{
	MH$K_DEV_FILE		= 0,		/* A file: O_DIRECT if it can, flock()		*/
	MH$K_DEV_BLK				/* A block device: O_DIRECT, O_EXCL		*/
	};

struct mh_bkdev_t;
struct mh_port_t;

typedef struct mh_bkreq_t {
	struct mh_bkreq_t *next;		/* Lists of MHBK: done, waiting, group		*/
	struct mh_bkreq_t *anext;		/* The list of the ones in the backend		*/
	int		op;			/* MH$K_BK_*					*/
	struct mh_bkdev_t *dev;
	int		sync;			/* MH$K_SYNC_*					*/
	uint64_t	off;
	uint32_t	len;
	uint8_t *	buf;
	int		err;			/* Output: errno, 0 - done			*/
	void *		ctx;			/* The command it is of: MH$HRB			*/
	int		(*cb) (struct mh_port_t *, struct mh_bkreq_t *);	/* Given back here, NULL - MH$MSCP_IODONE	*/

	/*
	**  MHBK: the step, what the step has moved, the range of whole sectors
	**  of a device of sectors over 512 octets and its bounce buffer, when
	**  it went in (for IOSTUCK); of an RMW: what is read of the first and
	**  of the last sector, the reads in the ring, the first error of them
	*/
	int		stage, locked, stuck;
	uint32_t	done;
	uint32_t	edone [2];
	int		einfl, eerr;
	uint64_t	aoff;
	uint32_t	alen;
	uint8_t *	bounce;
	uint64_t	t0;
} MH$BKREQ;

/*
**  The device under a unit: what MHBK keeps of it
*/
#define	MH$K_BK_LRU		512		/* The model of a cache: sectors at most	*/
#define	MH$K_BK_LRUN		4		/* ... and its sizes: 2, 16, 128, 512		*/
#define	MH$K_BK_CACHE		128		/* Sectors last written, kept for the RMW	*/

typedef struct mh_bkdev_t {
	int		fd;			/* -1 - not open				*/
	int		bfd;			/* A file: through the page cache (odd counts)	*/
	int		direct;			/* FD is O_DIRECT				*/
	int		type;			/* MH$K_DEV_*					*/
	uint32_t	ssz;			/* The sector: 512, 4096; a bigger one is RMW	*/

	/*
	**  The writes that hold a range of sectors and the ones that wait for
	**  it (a sector over 512 octets: read-modify-write)
	*/
	MH$BKREQ *	locks;
	MH$BKREQ *	lwhead;
	MH$BKREQ *	lwtail;

	/*
	**  Group commit: the writes done since the fdatasync in flight, the
	**  ones it covers
	*/
	MH$BKREQ *	gpend;
	MH$BKREQ *	ginfl;
	int		gbusy;
	MH$BKREQ	gsync;

	uint64_t	nrmw, nlockwait, nsync, nsyncw;
	uint64_t	nzero, nzfill;		/* ZERO; of them, zeros written to a file	*/

	/*
	**  What a cache of the sectors last written would save - a model, no
	**  data is kept: the first and the last sector of every write, the
	**  latest first (LRU); the sectors an RMW reads, how many of them are
	**  among the latest 2, 16, 128, 512 of the list
	*/
	uint64_t	lru [MH$K_BK_LRU];
	unsigned	nlru;
	uint64_t	nedge, nedgehit [MH$K_BK_LRUN];

	/*
	**  The cache of the first and the last sectors of the writes of a
	**  disk of sectors over 512 octets, the data in CDATA (allocated at
	**  the first write): what an RMW finds here it does not read.  The
	**  writes of a sector are in order (the ranges), so an entry is what
	**  the disk has; a write drops what it covers, a failed one too
	*/
	uint64_t	csec [MH$K_BK_CACHE];
	uint64_t	cstamp [MH$K_BK_CACHE];	/* 0 - free; the least is the oldest		*/
	uint64_t	cclock;
	uint8_t *	cdata;
	uint64_t	ncache;			/* Sectors an RMW took from it			*/
} MH$BKDEV;

/*
**  States of a command in progress: the step it waits for
*/
enum	{
	MH$K_HRB_NEW		= 0,
	MH$K_HRB_SEQ_WAIT,			/* The order of the unit holds it		*/
	MH$K_HRB_BUF_WAIT,			/* No buffer memory				*/
	MH$K_HRB_DRV_WAIT,			/* The backend has it				*/
	MH$K_HRB_SNDAT,				/* Its data goes to the client			*/
	MH$K_HRB_RETCNF,			/* ... sent, RET_CNF is awaited			*/
	MH$K_HRB_REQDAT,			/* The data of the client is asked, RET_DAT comes	*/

	MH$K_HRB_NSTATE				/* End-Of-List				*/
	};

/*
**  The steps of a command that moves data: READ = disk, out (, back, compare);
**  WRITE = in, disk (, disk, compare); COMPARE = in, disk, compare
*/
enum	{
	MH$K_PH_NONE		= 0,
	MH$K_PH_READ,				/* The disk is read into BUF			*/
	MH$K_PH_SEND,				/* BUF goes to the client			*/
	MH$K_PH_FETCH,				/* The client's data comes into BUF		*/
	MH$K_PH_WRITE,				/* BUF is written				*/
	MH$K_PH_ZERO,				/* ERASE					*/
	MH$K_PH_CMPDISK,			/* The disk is read into BUF2, to compare	*/
	MH$K_PH_CMPHOST				/* The client's data comes into BUF2		*/
	};

struct mh_node_t;
struct mh_cdt_t;
struct mh_unit_t;

/*
**  A command in progress of the MSCP server: HRB.  It is the identity of
**  its block transfers too - TAG goes in the XCT_ID and as the name of our
**  buffer.
*/
typedef struct mh_hrb_t {
	struct mh_hrb_t	*next;			/* The queue of the unit, or of BUF_WAIT	*/
	struct mh_hrb_t	*vcnext;		/* The block transfers of the circuit		*/
	int		state;			/* MH$K_HRB_*					*/
	int		phase;			/* MH$K_PH_*					*/
	unsigned	slot;			/* Index in the table of the port		*/
	uint32_t	tag;			/* Generation << 9 | slot			*/

	struct mh_node_t *node;
	struct mh_cdt_t	*cdt;
	uint32_t	lconid;			/* The connection is still the one it came on	*/
	struct mh_unit_t *unit;

	uint8_t		cmd [36];		/* The command: the end is built of it		*/
	uint8_t		op;
	uint16_t	mod;
	uint32_t	cmd_ref, bcnt, lbn;
	uint32_t	boff, bname;		/* The buffer of the client			*/
	uint32_t	cmd_sts;		/* GET COMMAND STATUS: down by 1 a step		*/

	uint8_t *	buf;			/* The data, BCNT rounded up to 4096		*/
	uint8_t *	buf2;			/* ... to compare with				*/
	uint32_t	bufsz;
	uint32_t	moved;			/* Octets sent or taken in this step		*/
	uint32_t	done;			/* BYTE_CNT of the end				*/

	int		aborted;		/* ABORT has come for it			*/
	int		orphan;			/* The connection is gone, the backend has it	*/
	int		cmpfail;		/* COMPARE: the data differ			*/

	uint64_t	t_cmd;			/* When the command came, ns			*/
	uint64_t	t_step;			/* When its step in the backend or a transfer began	*/
	uint64_t	t_bk, t_xfer;		/* The time of its steps so far			*/

	MH$BKREQ	bk;
} MH$HRB;

/*
**  A packet of the transport: from the PPC opcode on.  The data are in the pool of the circuit, PAYSZ octets a
**  packet: a slot owns its buffer, a packet moves from slot to slot by its octets or by an exchange of buffers.
*/
typedef struct mh_trpkt_t {
	uint16_t	len;
	uint32_t	seq;			/* Its number; the receive cache: of the slot	*/
	int		valid;			/* ... it holds one				*/
	uint8_t *	data;
} MH$TRPKT;

/*
**  The virtual circuit to a node and the SCS system of it, SB.  Allocated at the first START of the node, reset - not
**  freed - when the circuit closes.
*/
typedef struct mh_vc_t {
	int		pbstate;		/* MH$K_PB_*					*/
	uint32_t	gen;			/* ++ at every reset: a loop over the cache stops	*/

	uint32_t	nsu;			/* Next sequence number to use, 32 bits (TR V1.4)	*/
	uint32_t	lar;			/* Last ACK received				*/
	uint32_t	hsr;			/* Highest in order received: our ACK		*/
	unsigned	window, maxwin;
	unsigned	rto, retries;
	uint64_t	due;			/* Tick the head of the transmit cache times out	*/
	uint64_t	stdue;			/* ST_SENT: tick our START goes again		*/
	int		sack;			/* ACK owed: 1 - on the next tick, 2 - now	*/
	int		recover;		/* A timeout: a partial ACK resends the head	*/
	int		nofit;			/* A packet fitted no open channel: fail it	*/
	unsigned	nowed;			/* Packets taken since our last ACK		*/

	unsigned	paysz;			/* The data of a packet at most: by the MTU	*/
	uint8_t *	pool;			/* The buffers of the packets, MH$K_TR_NPKT	*/

	unsigned	nxmt;			/* Sent and not acknowledged: LAR+1 ...	*/
	MH$TRPKT	xmt [MH$K_TR_WINDOW];
	unsigned	nq, qhead;		/* Waiting for the window			*/
	MH$TRPKT	q [MH$K_TR_XMTQ];
	MH$TRPKT	rcv [MH$K_TR_RCVCACHE];	/* Out of order, slot = SEQ % size		*/

	/*
	**  What the START of the node told: its SB
	*/
	uint64_t	sysid;			/* 48 bits					*/
	uint16_t	maxdg, maxmsg;
	char		swtype [5], swvers [5], hwtype [5];
	uint64_t	incarn;
	uint32_t	opens;

	/*
	**  The connections: one request of ours is out at a time
	*/
	MH$CDT		cdt [MH$K_MAXCDT];
	uint16_t	cdtgen;
	int		reqcdt;			/* Index + 1 of the CDT our request is of	*/

	/*
	**  Block transfers waiting to go: the chunks of the head are made as
	**  the window opens, one transfer after the other (PEDRIVER requeues
	**  the one it has begun at the head of its command queue)
	*/
	MH$HRB *	blkhead;
	MH$HRB *	blktail;
} MH$VC;

/*
**  An adapter of a node seen on the LAN, and our channel to it: the server
**  has one adapter, so a channel is one adapter of the node.  The first
**  entry of a node is its owner: the virtual circuit, the connections and
**  the units ONLINE are of it.  An entry of another adapter of the same
**  node - the same system ID, the same name - points at the owner; the
**  packets of the circuit come by any open channel of the node and go by
**  the best one.  An entry is kept when the node falls silent - the
**  channel sequence number must not start over, the peer puts it in every
**  TR packet it sends us.
*/
typedef struct mh_node_t {
	uint8_t		mac [NISCA$K_SZ_MAC];	/* Its adapter					*/
	uint16_t	sysid;			/* DX source: low word of its SCSSYSTEMID	*/
	uint8_t		minor;			/* CC version it speaks				*/
	uint8_t		cclen;
	char		name [NISCA$K_SZ_NODENAME + 1];	/* ASCIZ, trailing blanks dropped	*/
	uint32_t	hellos;
	uint64_t	last;			/* Tick of the last frame			*/

	int		state;			/* MH$K_CH_*					*/
	uint64_t	due;			/* Tick of the handshake timer, 0 - not running	*/
	uint16_t	lcl_chseq;		/* LCL_CHAN_SEQ_NUM of our CC, never 0		*/
	uint16_t	rmt_chseq;		/* ... of the peer: RMT_CHAN_SEQ_NUM of our TR	*/
	uint8_t		pipe_quota;		/* What the peer told in its CCSTART/VERF/VACK	*/
	uint16_t	bufsz;			/* BUS_BUFFER_SIZE, 0 - not told (V1.1)		*/
	uint16_t	p_srv, r_srv;
	uint32_t	opens;			/* Times the channel came open			*/
	int		authfail;		/* AUTHFAIL has been reported for this node	*/
	int		boot;			/* The channel came of a SOLICIT_SRV: a boot driver	*/
	int		svclog;			/* SOLICIT reported: 1 served, -1 not ours, -2 RO	*/
	uint64_t	sollast;		/* Tick of its last SOLICIT_SRV			*/
	uint32_t	sollogs;		/* SOLICIT messages about it			*/

	MH$VC *		vc;			/* NULL - never had a START			*/
	struct mh_node_t *owner;		/* The entry of the node, NULL - this one	*/
	struct mh_node_t *xch;			/* Of an owner: the channel the circuit uses	*/
} MH$NODE;

#define	$MHOWNER(a_node)	((a_node)->owner ? (a_node)->owner : (a_node))

/*
**  A unit of the MSCP server
*/
typedef struct mh_unit_t {
	char		name [8];		/* DKA100, ASCIZ				*/
	char		path [256];
	int		ro;
	uint32_t	size;			/* UNT_SIZE: blocks of 512			*/
	uint8_t		unitid [8];		/* UNIT_ID: allocation class, number, name	*/
	uint32_t	media;			/* MEDIA_ID					*/
	uint32_t	volser;
	uint8_t		online [MH$K_MAXHOST / 8];	/* The hosts it is ONLINE for		*/
	char		ddr [8];		/* The name of the medium: RZ29, ASCIZ (GTUNM)	*/
	char		dvname [16];		/* $42$DKA100, MHUB$DKA100 with class 0, ASCIZ	*/
	MH$BKDEV	dev;			/* The file or the device			*/

	/*
	**  The order of the commands: how many run, a sequential
	**  one runs, the ones that wait for their turn
	*/
	unsigned	current;
	int		seq;
	MH$HRB *	qhead;
	MH$HRB *	qtail;

	uint64_t	nread, nwrite, rbytes, wbytes;
	MH$LAT		lat [MH$K_LAT_N];
	uint64_t	qint;			/* Sum over the ticks of the commands running and waiting	*/
} MH$UNIT;

/*
**  The reader of a Files-11 volume (MHODS): an extent of a file, a file -
**  its map and its end, the volume
*/
#define	MH$K_ODS_MAXMAP		128		/* Extents of a file, at most			*/
#define	MH$K_ODS_BUFSZ		(64 * 1024)	/* A read of the volume at most, whole pages	*/
#define	MH$K_ODS_NAMESZ		256		/* NAME.TYPE: 236 in ODS-5			*/

typedef struct mh_odsext_t {
	uint32_t	vbn;			/* The first VBN of it				*/
	uint32_t	count;			/* Blocks					*/
	uint64_t	lbn;
} MH$ODSEXT;

typedef struct mh_odsfile_t {
	uint32_t	num;			/* FID: the number, the sequence		*/
	uint16_t	seq;
	uint32_t	efblk;			/* End of file: its block, its first free octet	*/
	uint16_t	ffbyte;
	uint32_t	hiblk;			/* Blocks allocated, as the header says		*/
	uint32_t	blocks;			/* ... as the map has them			*/
	uint64_t	size;			/* Octets to the end of file			*/
	uint8_t		rtype;			/* FAT: record type, attributes, size of the VFC area	*/
	uint8_t		rattrib;
	uint8_t		vfcsize;
	uint16_t	fileprot;		/* FH2$W_FILEPROT				*/
	int		satacl;			/* An ACE gives read to VMS$SATELLITE_ACCESS	*/
	unsigned	nmap;
	MH$ODSEXT	map [MH$K_ODS_MAXMAP];
} MH$ODSFILE;

typedef struct mh_ods_t {
	int		fd;			/* The descriptor of the unit			*/
	uint64_t	size;			/* ... its size, octets				*/
	uint8_t *	buf;			/* MH$K_ODS_BUFSZ, page aligned			*/
	uint8_t		level;			/* Structure level: 2, 5			*/
	uint16_t	ibmapvbn;
	uint16_t	ibmapsize;
	uint32_t	ibmaplbn;
	uint32_t	maxfiles;
	char		volname [13];		/* ASCIZ, trailing blanks dropped		*/
	MH$ODSFILE	indexf;			/* INDEXF.SYS: where the headers are		*/
	char		why [192];		/* What went wrong, for the message		*/
} MH$ODS;

/*
**  The LAN port: one adapter
*/
typedef struct mh_port_t {
	int		sd;			/* AF_PACKET socket				*/
	int		ifindex;
	int		mtu;
	char		ifname [MH$K_SZ_IFNAME];
	uint8_t		mac [NISCA$K_SZ_MAC];	/* Our adapter					*/
	uint8_t		gmac [NISCA$K_SZ_MAC];	/* The group multicast				*/
	uint16_t	group;
	uint16_t	sysid;			/* Low word of SCSSYSTEMID: the DX address	*/
	uint8_t		auth [MH$K_SZ_AUTH];
	uint8_t		ccname [1 + NISCA$K_SZ_NODENAME];	/* ASCIC, blank-padded		*/
	uint8_t		devname [NISCA$K_SZ_DEVNAME];	/* ASCIC name of the adapter		*/
	uint16_t	bufsz;			/* BUS_BUFFER_SIZE				*/
	uint64_t	incarn;			/* SWINCARN: VMS time we started		*/
	int		passive;
	int		trace;

	uint64_t	tick;			/* The 20 ms clock				*/
	uint64_t	next_hello;
	int		announcing;		/* The listen period is over			*/

	unsigned	nnode;
	MH$NODE		nodes [MH$K_MAXNODE];

	uint64_t	rx_frames, rx_bytes, rx_cc, rx_tr, rx_drop, rx_own, rx_auth;
	uint64_t	tx_frames, tx_bytes, tx_err;
	uint64_t	tr_tx, tr_rexmt, tr_rx, tr_dup, tr_ooo, tr_old;
	int		ackmode;		/* MH$K_ACK_*					*/
	uint64_t	tr_rsvp;		/* Packets taken that asked for an ACK		*/
	uint64_t	tr_ackpig;		/* ACKs owed paid by a packet of ours		*/
	uint64_t	tr_ackbare [MH$K_ACKW_N];	/* ... by a bare ACK, by why		*/

	/*
	**  The MSCP server
	*/
	uint8_t		alloclass;
	unsigned	nunit;
	MH$UNIT		units [MH$K_MAXUNIT];
	uint8_t		hosts [MH$K_MAXHOST / 8];	/* Host numbers in use			*/
	unsigned	hostseed;
	int		sync;			/* MH$K_SYNC_*					*/
	uint16_t	credits;		/* We give a client of MSCP$DISK		*/

	MH$HRB *	hrb [MH$K_MAXHRB];	/* Commands in progress, by slot		*/
	unsigned	nhrb, hrbseed;
	uint32_t	hrbgen;
	uint64_t	bufused;		/* Octets of data buffers			*/
	MH$HRB *	bwhead;			/* Waiting for buffer memory			*/
	MH$HRB *	bwtail;

	uint64_t	blk_snt, blk_req, blk_ret, blk_cnf, blk_bad, blk_bytes_out, blk_bytes_in;
	unsigned	tr_maxwin;		/* The widest the window has been		*/

	/*
	**  The MOP server: its sockets, V3 and V4, and the satellites
	*/
	int		mopsd [MH$K_MOP_NFMT];
	unsigned	nsat;
	MH$MOPSAT	sats [MH$K_MAXSAT];
	uint64_t	mop_rx, mop_other;	/* MOP messages taken; of unknown adapters	*/

	/*
	**  BOOTP and TFTP of the I64 satellites: the sockets, our address,
	**  the transfers
	*/
	int		ipsd [MH$K_IP_NSOCK];
	uint32_t	ipaddr, ipmask, gateway;	/* Host order; 0 - none			*/
	uint16_t	portseed;
	MH$TFTPXFER	xfer [MH$K_TFTP_MAXXFER];
	uint64_t	ip_rx, ip_tx, ip_bad, ip_other, arp_rx;

	/*
	**  The tests take the frames here instead of the socket
	*/
	int		(*xmit) (struct mh_port_t *a_port, const uint8_t *a_frame, unsigned a_len);
} MH$PORT;

/*
**  MHUTL.C
*/
int	mh$inimsg	(void);
int	mh$vmstime	(uint64_t *a_vmstime);
int	mh$tz_set	(const char *a_spec);
int	mh$tz_name	(char *a_buf, unsigned a_bufsz);
int	mh$unix2vms	(int64_t a_sec, int64_t a_nsec, uint64_t *a_vmstime);
int	mh$hex2bin	(const char *a_hex, unsigned a_hexlen, uint8_t *a_bin, unsigned a_binsz);
int	mh$hms		(const char *a_txt, size_t a_len, uint8_t *a_hh, uint8_t *a_mm, uint8_t *a_ss, size_t *a_pos);
int	mh$scanerr	(const char *a_what, const char *a_txt, size_t a_pos, int a_sts);
int	mh$mac2str	(const uint8_t *a_mac, char *a_out, unsigned a_outsz);
uint64_t mh$now_ns	(void);

#define	$MHMSG(a_sts, ...)	$PUTMSG_FAO((a_sts), ##__VA_ARGS__)

/*
**  MHSTAT.C
*/
int	mh$stat_open	(MH$PORT *a_port, const MH$CFG *a_cfg, const char *a_ident);
int	mh$stat_tick	(MH$PORT *a_port);
int	mh$stat_close	(void);

/*
**  MHMBUS.C
*/
int	mh$mbus_start	(const char *a_spec);
int	mh$mbus_stop	(void);
int	mh$mbus_answer	(uint8_t *a_pdu, unsigned a_len, unsigned *a_rlen);
int	mh$mbus_port	(const char *a_txt, size_t a_len, uint16_t *a_port, size_t *a_pos);

/*
**  MHHLP.C
*/
int	mh$help		(const char *a_topic);

/*
**  MHLAN.C
*/
int	mh$lan_open	(MH$PORT *a_port, const char *a_ifname);
int	mh$lan_join	(MH$PORT *a_port, const uint8_t *a_mac);
int	mh$lan_close	(MH$PORT *a_port);
int	mh$lan_send	(MH$PORT *a_port, const uint8_t *a_dst, const uint8_t *a_data, unsigned a_len);
int	mh$lan_recv	(MH$PORT *a_port, uint8_t *a_frame, unsigned a_frmsz, unsigned *a_len);
int	mh$lan_mop_open	(MH$PORT *a_port);
int	mh$lan_mop_recv	(MH$PORT *a_port, unsigned a_fmt, uint8_t *a_frame, unsigned a_frmsz, unsigned *a_len);
int	mh$lan_mop_send	(MH$PORT *a_port, unsigned a_fmt, const uint8_t *a_frame, unsigned a_len);
int	mh$lan_ip_open	(MH$PORT *a_port);
int	mh$lan_ip_recv	(MH$PORT *a_port, unsigned a_sock, uint8_t *a_frame, unsigned a_frmsz, unsigned *a_len);
int	mh$lan_ip_send	(MH$PORT *a_port, unsigned a_sock, const uint8_t *a_frame, unsigned a_len);

/*
**  MHMOP.C
*/
int	mh$mop_init	(MH$PORT *a_port, const MH$CFG *a_cfg);
int	mh$mop_input	(MH$PORT *a_port, unsigned a_fmt, const uint8_t *a_frame, unsigned a_len);
int	mh$mop_tick	(MH$PORT *a_port);
int	mh$mop_stats	(MH$PORT *a_port);
int	mh$mop_mac	(const char *a_txt, size_t a_len, uint8_t *a_mac, size_t *a_pos);
int	mh$mop_ip	(const char *a_txt, size_t a_len, uint32_t *a_ip, size_t *a_pos);
int	mh$mop_size	(const char *a_txt, size_t a_len, unsigned *a_size, size_t *a_pos);

/*
**  MHTFTP.C
*/
int	mh$tftp_init	(MH$PORT *a_port, const MH$CFG *a_cfg);
int	mh$tftp_input	(MH$PORT *a_port, unsigned a_sock, const uint8_t *a_frame, unsigned a_len);
int	mh$tftp_tick	(MH$PORT *a_port);
int	mh$tftp_stats	(MH$PORT *a_port);
int	mh$tftp_ipaddr	(const char *a_txt, size_t a_len, uint32_t *a_addr, int *a_plen, size_t *a_pos);
int	mh$tftp_optval	(const char *a_txt, size_t a_len, uint64_t *a_val, size_t *a_pos);

/*
**  MHCC.C
*/
int	mh$cc_init	(MH$PORT *a_port, const MH$CFG *a_cfg);
int	mh$cc_build	(MH$PORT *a_port, unsigned a_type, uint16_t a_chseq, uint8_t *a_cc, unsigned a_ccsz, unsigned *a_len);
int	mh$cc_tick	(MH$PORT *a_port);
int	mh$cc_shutdown	(MH$PORT *a_port);
int	mh$cc_input	(MH$PORT *a_port, const uint8_t *a_frame, unsigned a_len);
int	mh$dx_build	(const MH$PORT *a_port, const uint8_t *a_dxdst, uint8_t *a_dx);
int	mh$cc_restart	(MH$PORT *a_port, MH$NODE *a_node, const char *a_why);
int	mh$cc_vcopen	(const MH$PORT *a_port, const MH$NODE *a_owner, const MH$NODE *a_but);
MH$NODE *mh$cc_chan	(MH$PORT *a_port, MH$NODE *a_owner, unsigned a_len);
unsigned mh$cc_bufsz	(const MH$PORT *a_port, const MH$NODE *a_owner);

/*
**  MHTR.C
*/
int	mh$tr_open	(MH$PORT *a_port, MH$NODE *a_node);
int	mh$tr_close	(MH$NODE *a_node);
int	mh$tr_closeall	(MH$PORT *a_port);
int	mh$tr_reset	(MH$PORT *a_port, MH$NODE *a_node);
int	mh$tr_input	(MH$PORT *a_port, MH$NODE *a_node, const MH$NODE *a_chan, const uint8_t *a_tr, unsigned a_len);
int	mh$tr_tick	(MH$PORT *a_port, MH$NODE *a_node);
int	mh$tr_flush	(MH$PORT *a_port);
int	mh$tr_send_dg	(MH$PORT *a_port, MH$NODE *a_node, const uint8_t *a_ppd, unsigned a_len);
int	mh$tr_send_seq	(MH$PORT *a_port, MH$NODE *a_node, const uint8_t *a_ppd, unsigned a_len);
int	mh$tr_send_ppc	(MH$PORT *a_port, MH$NODE *a_node, const uint8_t *a_pay, unsigned a_len);
int	mh$tr_kick	(MH$PORT *a_port, MH$NODE *a_node);

/*
**  MHBLK.C
*/
int	mh$blk_send	(MH$PORT *a_port, MH$HRB *a_hrb);
int	mh$blk_request	(MH$PORT *a_port, MH$HRB *a_hrb);
int	mh$blk_chunk	(MH$PORT *a_port, MH$NODE *a_node, uint8_t *a_pay, unsigned *a_len);
int	mh$blk_input	(MH$PORT *a_port, MH$NODE *a_node, const uint8_t *a_pay, unsigned a_len);
int	mh$blk_cancel	(MH$PORT *a_port, MH$HRB *a_hrb);

/*
**  MHPPD.C
*/
int	mh$ppd_input	(MH$PORT *a_port, MH$NODE *a_node, unsigned a_opc, const uint8_t *a_ppd, unsigned a_len);
int	mh$ppd_close	(MH$PORT *a_port, MH$NODE *a_node, const char *a_why);
int	mh$ppd_shutdown	(MH$PORT *a_port);
int	mh$ppd_start_path (MH$PORT *a_port, MH$NODE *a_node);
int	mh$ppd_tick	(MH$PORT *a_port, MH$NODE *a_node);

/*
**  MHSCS.C
*/
int	mh$scs_input	(MH$PORT *a_port, MH$NODE *a_node, const uint8_t *a_scs, unsigned a_len);
int	mh$scs_reset	(MH$PORT *a_port, MH$NODE *a_node);
int	mh$scs_send	(MH$PORT *a_port, MH$NODE *a_node, MH$CDT *a_cdt, const uint8_t *a_msg, unsigned a_len);
int	mh$scs_disconnect (MH$PORT *a_port, MH$NODE *a_node, MH$CDT *a_cdt, const char *a_why);

/*
**  MHMSCP.C
*/
int	mh$mscp_init	(MH$PORT *a_port, const MH$CFG *a_cfg);
int	mh$mscp_connect	(MH$PORT *a_port, MH$NODE *a_node, MH$CDT *a_cdt);
int	mh$mscp_disconnect (MH$PORT *a_port, MH$NODE *a_node, MH$CDT *a_cdt);
int	mh$mscp_stats	(MH$PORT *a_port);
int	mh$mscp_name	(const char *a_txt, size_t a_len, unsigned *a_num, size_t *a_pos);
int	mh$mscp_media	(const char *a_unit, const char *a_media, size_t a_len, uint32_t *a_id, size_t *a_pos);
int	mh$mscp_sector	(const char *a_txt, size_t a_len, unsigned *a_ssz, size_t *a_pos);
int	mh$mscp_check_service (const MH$PORT *a_port, const uint8_t *a_svc, unsigned *a_unit);
const char *mh$mscp_opname (const MH$HRB *a_hrb);
int	mh$mscp_input	(MH$PORT *a_port, MH$NODE *a_node, MH$CDT *a_cdt, const uint8_t *a_cmd, unsigned a_len);
int	mh$mscp_xferdone (MH$PORT *a_port, MH$HRB *a_hrb, int a_ok);
int	mh$mscp_iodone	(MH$PORT *a_port, MH$HRB *a_hrb);
MH$HRB *mh$mscp_hrb	(MH$PORT *a_port, MH$NODE *a_node, uint32_t a_lconid, uint32_t a_tag);

/*
**  MHODS.C
*/
int	mh$ods_open	(MH$ODS *a_ods, int a_fd, uint64_t a_size);
int	mh$ods_close	(MH$ODS *a_ods);
int	mh$ods_lookup	(MH$ODS *a_ods, const char *a_path, MH$ODSFILE *a_file);
int	mh$ods_read	(MH$ODS *a_ods, const MH$ODSFILE *a_file, uint32_t a_vbn, uint32_t a_count, uint8_t *a_buf);

/*
**  MHBK.C
*/
int	mh$bk_init	(void);
int	mh$bk_open	(MH$BKDEV *a_dev, const char *a_path, int a_ro, uint32_t a_ssz, uint64_t *a_size);
int	mh$bk_fd	(void);
int	mh$bk_submit	(MH$BKREQ *a_req);
int	mh$bk_reap	(MH$PORT *a_port);
int	mh$bk_wait	(MH$PORT *a_port, int a_ms);
int	mh$bk_tick	(MH$PORT *a_port);

#ifdef	__cplusplus
}
#endif

#endif	/* __MHDEF$H__ */
