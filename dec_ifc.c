/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / IFC building model decoder filter
 *
 *  Point clouds of MPEG G-PCC (ISO/IEC 23090-9). What leaves is a file, in PLY,
 *  that a viewer of 3D models draws: mesh3d, as a picture or as a scene. A
 *  sequence gives its first model.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>

#include "ifc_decode.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

typedef struct
{
	GF_FilterPid *ipid, *opid;
	Bool done;
} GF_IFCDecCtx;

static GF_Err ifcdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_IFCDecCtx *ctx = (GF_IFCDecCtx *)gf_filter_get_udta(filter);
	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;
	ctx->ipid = pid;
	/* the whole file in one packet */
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);
	return GF_OK;
}

static Bool ifcdec_process_event(GF_Filter *filter, const GF_FilterEvent *evt)
{
	/* what draws the glTF file seeks in it, not in this one */
	return GF_FALSE;
}

static GF_Err ifcdec_process(GF_Filter *filter)
{
	GF_IFCDecCtx *ctx = (GF_IFCDecCtx *)gf_filter_get_udta(filter);
	GF_FilterPacket *pck, *dst;
	IfcModel model;
	const u8 *data;
	u8 *output;
	u32 size;
	int res;

	if (ctx->done)
		return GF_EOS;
	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			ctx->done = GF_TRUE;
			return GF_EOS;
		}
		return GF_OK;
	}
	data = gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}
	ctx->done = GF_TRUE;
	res = ifc_decode(data, size, &model);
	gf_filter_pid_drop_packet(ctx->ipid);
	if (res)
	{
		GF_Err e = (res == IFC_ERR_MEMORY) ? GF_OUT_OF_MEM : GF_NON_COMPLIANT_BITSTREAM;
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[IFCDec] %s\n", model.message[0] ? model.message : (res == IFC_ERR_MEMORY) ? "Out of memory" : (res == IFC_ERR_EMPTY) ? "No shape in this file" : "Damaged file"));
		ifc_free(&model);
		/* no output pid yet: without this, the session waits for one */
		gf_filter_setup_failure(filter, e);
		return e;
	}
	if (model.failed)
		GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[IFCDec] %u products are left out: their shape could not be made\n", (u32)model.failed));
	GF_LOG(GF_LOG_INFO, GF_LOG_CODEC, ("[IFCDec] %s: %u products, %u triangles\n", model.schema, (u32)model.products, (u32)model.triangles));

	ctx->opid = gf_filter_pid_new(filter);
	if (ctx->opid)
	{
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_FILE));
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_FILE_EXT, &PROP_STRING("glb"));
		gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_MIME, &PROP_STRING("model/gltf-binary"));
	}
	dst = (ctx->opid && (model.size < 0xFFFFFFFF)) ? gf_filter_pck_new_alloc(ctx->opid, (u32)model.size, &output) : NULL;
	if (!dst)
	{
		ifc_free(&model);
		return GF_OUT_OF_MEM;
	}
	memcpy(output, model.glb, model.size);
	ifc_free(&model);
	gf_filter_pck_set_framing(dst, GF_TRUE, GF_TRUE);
	gf_filter_pck_set_sap(dst, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst);
	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

static const char *ifcdec_probe_data(const u8 *data, u32 size, GF_FilterProbeScore *score)
{
	if (!ifc_probe(data, size))
		return NULL;
	*score = GF_FPROBE_SUPPORTED;
	return "application/x-ifc";
}

static const GF_FilterCapability IFCDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "ifc"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "application/x-ifc"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
};

GF_FilterRegister IFCDecoderRegister = {
	.name = "ifcdec",
	GF_FS_SET_DESCRIPTION("IFC building model decoder")
		GF_FS_SET_HELP("This filter reads building models of IFC (ISO 16739) and gives them as binary glTF files, that a viewer of 3D models draws.")
			.private_size = sizeof(GF_IFCDecCtx),
	/* a filter that turns a file into another one is only taken in the middle of a
	   chain with this flag: from the network to a scene of the compositor, say */
	.flags = GF_FS_REG_HIDE_WEIGHT,
	SETCAPS(IFCDecCaps),
	.configure_pid = ifcdec_configure_pid,
	.process = ifcdec_process,
	.process_event = ifcdec_process_event,
	.probe_data = ifcdec_probe_data,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE ifcdec_register(GF_FilterSession *session)
{
	return &IFCDecoderRegister;
}
#include "filter_register.h"
__attribute__((constructor))
void register_ifcdec(void) {
    gf_filter_auto_register("ifcdec", ifcdec_register);
}
