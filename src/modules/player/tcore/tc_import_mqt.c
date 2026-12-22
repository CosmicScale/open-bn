/*
 * The MQT file of an import: the ATRAC3 data the encoder wrote to the temporary file become the media data of a new
 * MQT file, behind a movie resource with one sound track whose sample description carries the keys, certificate,
 * signature and content attributes of the protection.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tsalwrap.h"
#include "tc_types.h"
#include "tc_log.h"
#include "tc_internal.h"
#include "tc_icvman.h"
#include "tc_system.h"
#include "ri_mqt_params.h"
#include "tc_mqt_common.h"
#include "tc_import.h"
#include "tc_import_util.h"
#include "tc_import_mqt.h"

/* The seconds from the epoch of MQT times (1904-01-01) to the epoch of time() (1970-01-01). */
#define MQT_TIME_EPOCH_OFFSET 0x7C25B080

/* The bytes a chunk of the media data holds at most. */
#define MQT_MAX_CHUNK_SIZE 0x2000

/* The samples of PCM data one ATRAC3 frame (one sample of the media) holds. */
#define MQT_AT3_SAMPLES_PER_FRAME 1024

/* The attributes the core writes in the attribute atom. */
#define MQT_ATTR_A000 0x41303030 /* "A000" */
#define MQT_ATTR_A001 0x41303031 /* "A001" */
#define MQT_ATTR_A002 0x41303032 /* "A002" */
#define MQT_ATTR_A017 0x41303137 /* "A017" */
#define MQT_ATTR_A022 0x41303232 /* "A022" */

/* The content attributes of the sample description and the size of each. */
#define MQT_CATB_NUM_ATTRS 5
#define MQT_CATB_ATTR_SIZE 16

/* The size of the header of an atom. */
#define MQT_ATOM_HEADER_SIZE 8

/* The types of the security files of the import service, as open_icv() knows them. */
#define ICV_TYPE_CERT 0x200
#define ICV_TYPE_EKB 0x1000

/*
 * Returns TC_TRUE if sample sample_no (counted from 1) of sample_size bytes is the last one of its chunk of
 * samples_per_chunk samples, or the last one that fits in MQT_MAX_CHUNK_SIZE bytes.
 */
static tc_bool_t mqt_is_last_sample_in_chunk(u_int32_t sample_no, u_int32_t sample_size, u_int32_t samples_per_chunk)
{
	u_int32_t max_size;
	u_int32_t chunk_size;
	u_int64_t offset;

	max_size = MQT_MAX_CHUNK_SIZE / sample_size * sample_size;
	chunk_size = sample_size * samples_per_chunk;
	offset = (sample_no * sample_size) % chunk_size;
	if (offset == 0 || offset == max_size)
		return TC_TRUE;
	return TC_FALSE;
}

/* Returns the local time as an MQT time: the seconds since 1904-01-01. */
static u_int32_t make_mqt_time(void)
{
	time_t now;
	struct tm *tm;

	now = time(NULL);
	tm = localtime(&now);
	return now + MQT_TIME_EPOCH_OFFSET + tm->tm_gmtoff;
}

/* Sets the movie header of movie: created now, at the sampling rate. Returns TC_OK or TC_ERR_MQT_IO. */
static tc_result_t mqt_set_default_movie_resource_params(MqtAtomPackage *movie)
{
	MqtMovieResourceParams params;

	memset(&params, 0, sizeof(params));
	params.CreationTime = make_mqt_time();
	params.ModificationTime = make_mqt_time();
	params.TimeScale = MQT_SAMPLING_RATE;
	if (mqtSetMovieResourceParams(movie, &params) != MQT_RET_OK)
		return TC_ERR_MQT_IO;
	return TC_OK;
}

/* Adds to track the user data of an original track. Returns TC_OK, TC_ERR_OUT_OF_MEM or TC_ERR_MQT_IO. */
static tc_result_t mqt_add_default_user_data(MqtAtomPackage *track)
{
	MqtTrackPropertyAtom tkpt;
	MqtAtomPackage *udta;
	mqt_ret_t ret;

	memset(&tkpt, 0, sizeof(tkpt));
	if ((udta = mqtNewUserData(track)) == NULL)
		return TC_ERR_OUT_OF_MEM;
	tkpt.size = sizeof(tkpt);
	tkpt.type = MQT_TYPE_TKPT;
	tkpt.Version = 0;
	tkpt.Flags[0] = 0;
	tkpt.Flags[1] = 0;
	tkpt.Flags[2] = 0;
	tkpt.PresentationType = MQT_TYPE_ORIG;
	tkpt.Priority = 0;
	ret = mqtAddUserDataEnt(udta, &tkpt);
	if (ret != MQT_RET_OK) {
		if (ret == MQT_RET_MALLOC_FAILED)
			return TC_ERR_OUT_OF_MEM;
		return TC_ERR_MQT_IO;
	}
	return TC_OK;
}

/*
 * Sets the track header of track (created now, enabled, full volume) and its user data. Returns TC_OK, or the result
 * that failed, logged with the line.
 */
static tc_result_t mqt_set_default_track_params(MqtAtomPackage *track)
{
	MqtTrackParams params;
	mqt_ret_t ret;
	tc_result_t result;
	int line;

	memset(&params, 0, sizeof(params));
	params.CreationTime = make_mqt_time();
	params.ModificationTime = make_mqt_time();
	params.TrackID = 1;
	params.Volume = 0x100;
	params.TrackWidth = 0;
	params.TrackHeight = 0;
	params.Flags[0] = 0;
	params.Flags[1] = 0;
	params.Flags[2] = 3;
	params.Reserved[0] = 0;
	params.Reserved[1] = 0;
	params.Reserved[2] = 0;
	params.Reserved[3] = 0;
	if ((ret = mqtSetTrackParams(track, &params)) != MQT_RET_OK) {
		if (ret == MQT_RET_MALLOC_FAILED) {
			line = __LINE__;
			result = TC_ERR_OUT_OF_MEM;
			goto end;
		}
		line = __LINE__;
		result = TC_ERR_MQT_IO;
		goto end;
	}
	if ((result = mqt_add_default_user_data(track)) != TC_OK) {
		line = __LINE__;
		goto end;
	}
	return TC_OK;

end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Sets the media header of the sound media media (created now, at the sampling rate) and its handlers. Returns TC_OK,
 * TC_ERR_OUT_OF_MEM or TC_ERR_MQT_IO.
 */
static tc_result_t mqt_set_default_media_params(MqtAtomPackage *media)
{
	MqtMediaParams params;
	char media_handler_name[] = "Sound Media Handler";
	char data_handler_name[] = "URL Data Handler";
	mqt_ret_t ret;

	memset(&params, 0, sizeof(params));
	params.MediaType = MQT_MEDIA_TYPE_SOUN;
	params.TimeScale = MQT_SAMPLING_RATE;
	params.CreationTime = make_mqt_time();
	params.ModificationTime = make_mqt_time();
	params.MediaHandlerSubType = MQT_TYPE_SOUN;
	params.MediaHandlerName = media_handler_name;
	params.DataHandlerSubType = MQT_TYPE_URL;
	params.DataHandlerName = data_handler_name;
	ret = mqtSetMediaParams(media, &params);
	if (ret != MQT_RET_OK) {
		if (ret == MQT_RET_MALLOC_FAILED)
			return TC_ERR_OUT_OF_MEM;
		return TC_ERR_MQT_IO;
	}
	return TC_OK;
}

/*
 * Sets the sound description desc of the protected ATRAC3 data: stereo, 16 bits at the sampling rate, with the
 * sample description stsd. Returns TC_OK, TC_ERR_OUT_OF_MEM or TC_ERR_MQT_IO.
 */
static tc_result_t mqt_set_default_soun_params(MqtSampleDescriptionTable *desc, mqt_stsd_t *stsd)
{
	MqtSoundParams params;
	mqt_ret_t ret;

	memset(&params, 0, sizeof(params));
	params.dataFormat = MQT_TYPE_DRMA;
	params.numChannels = 2;
	params.sampleSize = 16;
	params.sampleRate = MQT_SAMPLING_RATE << 16;
	params.samplesPerPacket = MQT_AT3_SAMPLES_PER_FRAME;
	params.bytesPerPacket = 0;
	params.bytesPerFrame = 0;
	params.bytesPerSample = 2;
	ret = mqtSetSampleDescATR3(desc, &params, stsd);
	if (ret != MQT_RET_OK) {
		if (ret == MQT_RET_MALLOC_FAILED)
			return TC_ERR_OUT_OF_MEM;
		return TC_ERR_MQT_IO;
	}
	return TC_OK;
}

/*
 * Copies the media data of media chunk by chunk from the encoded data in enc_fd to the MQT file mqt_fd at *offset_p,
 * and sets the offset of each chunk. *offset_p is left at the end of the data written. Returns TC_OK, or the result
 * that failed, logged with the line.
 */
static tc_result_t mqt_write_media_data(int enc_fd, int mqt_fd, MqtAtomPackage *media, MqtMediaDataSet *set,
    off_t *offset_p)
{
	u_char *buf;
	u_int32_t chunk_no;
	u_int32_t chunk_size;
	mqt_ret_t ret;
	tc_result_t result;
	int line;

	if (tc_lseek_set(enc_fd, 0) == -1) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto end;
	}
	if (tc_lseek_set(mqt_fd, *offset_p) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto end;
	}
	buf = malloc(mqtGetMaxChunkSize(set->stsc, set->stsz, set->stco));
	if (buf == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto end;
	}
	for (chunk_no = 0; chunk_no < set->NumberOfChunks; chunk_no++) {
		if ((ret = mqtGetChunkSize(media, chunk_no, &chunk_size)) != MQT_RET_OK) {
			result = TC_ERR_MQT_IO;
			line = __LINE__;
			goto error;
		}
		if (tc_read(enc_fd, buf, chunk_size) != chunk_size) {
			result = TC_ERR_FATAL;
			line = __LINE__;
			goto error;
		}
		if ((*offset_p = tc_lseek_cur(mqt_fd, 0)) == -1) {
			result = TC_ERR_MQT_IO;
			line = __LINE__;
			goto error;
		}
		if (mqtSetChunkOffset(media, chunk_no, *offset_p) != ret) {
			result = TC_ERR_MQT_IO;
			line = __LINE__;
			goto error;
		}
		if (tc_write(mqt_fd, buf, chunk_size) != chunk_size) {
			result = TC_ERR_MQT_IO;
			line = __LINE__;
			goto error;
		}
	}
	if ((*offset_p = tc_lseek_cur(mqt_fd, 0)) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto error;
	}
	free(buf);
	return TC_OK;

error:
	free(buf);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/* Stores v at buf as 4 bytes, the most significant first. */
static void mqt_set_uint32(u_int32_t v, u_char *buf)
{
	buf[0] = v >> 24;
	buf[1] = v >> 16;
	buf[2] = v >> 8;
	buf[3] = v;
}

/* Writes v to fd as 4 bytes, the most significant first. Returns the result of tc_write(). */
static ssize_t tc_write_mqt_uint32(int fd, u_int32_t v)
{
	u_char buf[4];

	mqt_set_uint32(v, buf);
	return tc_write(fd, buf, sizeof(buf));
}

/*
 * Makes the MQT file mqt_fd of the ATRAC3 data at bitrate, a tc_at3_bitrate_t, in enc_fd: the media data atom with
 * the data, then the movie resource of a sound track with the sample description stsd at the start of the file.
 * Returns TC_OK, or the result of the call that failed, logged with the line.
 */
tc_result_t mqt_conv_enc_at3_to_mqt(int enc_fd, mqt_stsd_t *stsd, int mqt_fd, int bitrate)
{
	MqtMediaDataSet set;
	/* The bytes of a frame and the frames of a chunk of each bitrate. */
	u_int32_t at3_params[8][2] = {
		{ 96, 169 },
		{ 136, 119 },
		{ 192, 84 },
		{ 272, 59 },
		{ 304, 53 },
		{ 384, 42 },
		{ 424, 38 },
		{ 512, 31 },
	};
	MqtAtomPackage *movie;
	MqtAtomPackage *track;
	MqtAtomPackage *media;
	MqtSampleDescriptionTable *desc;
	u_int32_t movie_size;
	u_int32_t mdat_offset;
	off_t offset;
	u_int32_t num_samples;
	u_int32_t i;
	tc_bool_t chunk_end;
	u_char *buf;
	ssize_t size = 4;
	tc_result_t result;
	int line;

	if ((movie = mqtNewMovieResource(NULL)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto end;
	}
	if ((result = mqt_set_default_movie_resource_params(movie)) != TC_OK) {
		line = __LINE__;
		goto dispose;
	}
	if ((track = mqtNewTrack(movie, NULL)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto dispose;
	}
	if ((result = mqt_set_default_track_params(track)) != TC_OK) {
		line = __LINE__;
		goto dispose;
	}
	if ((media = mqtNewMedia(track, MQT_MEDIA_TYPE_SOUN)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto dispose;
	}
	if ((result = mqt_set_default_media_params(media)) != TC_OK) {
		line = __LINE__;
		goto dispose;
	}
	if ((desc = mqtNewSampleDescATR3(media, NULL)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto dispose;
	}
	if ((result = mqt_set_default_soun_params(desc, stsd)) != TC_OK) {
		line = __LINE__;
		goto dispose;
	}
	if (mqtBeginMediaDataSet(media, &set, 0) != MQT_RET_OK) {
		line = __LINE__;
		result = TC_ERR_MQT_IO;
		goto dispose;
	}
	if ((offset = tc_lseek_end(enc_fd, 0)) == -1) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto dispose;
	}
	num_samples = offset / at3_params[bitrate][0];
	for (i = 0; i < num_samples; i++) {
		if (mqt_is_last_sample_in_chunk(i + 1, at3_params[bitrate][0], at3_params[bitrate][1]) == TC_TRUE
		    || i == num_samples - 1)
			chunk_end = TC_TRUE;
		else
			chunk_end = TC_FALSE;
		if (mqtAddMediaSample(&set, i + 1, at3_params[bitrate][0], MQT_AT3_SAMPLES_PER_FRAME, 1, chunk_end)
		    != MQT_RET_OK) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto dispose;
		}
	}
	if (mqtEndMediaDataSet(media, &set, 0) != MQT_RET_OK) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto dispose;
	}
	if (mqtGetMovieResourceSize(movie, &movie_size) != MQT_RET_OK) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	mdat_offset = movie_size;
	if (tc_lseek_set(mqt_fd, mdat_offset) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if (tc_write_mqt_uint32(mqt_fd, 0) != 4) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	size = 4;
	if (tc_write_mqt_uint32(mqt_fd, MQT_TYPE_MDAT) != size) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if ((offset = tc_lseek_cur(mqt_fd, 0)) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if ((result = mqt_write_media_data(enc_fd, mqt_fd, media, &set, &offset)) != TC_OK) {
		line = __LINE__;
		goto dispose;
	}
	if (tc_lseek_set(mqt_fd, mdat_offset) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if (tc_write_mqt_uint32(mqt_fd, offset - mdat_offset) != size) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if (tc_lseek_set(mqt_fd, 0) == -1) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto dispose;
	}
	if ((buf = malloc(movie_size)) == NULL) {
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto dispose;
	}
	if (mqtGetMovieResource(movie, buf) != MQT_RET_OK) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto error;
	}
	if (tc_write(mqt_fd, buf, movie_size) != movie_size) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto error;
	}
	free(buf);
	if (mqtDisposeMovieResource(movie) != MQT_RET_OK) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto end;
	}
	return TC_OK;

error:
	free(buf);
dispose:
	mqtDisposeMovieResource(movie);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}

/*
 * Makes the MQT file of the import: the sample description of the track takes the EKB and the certificate of the
 * import service, the content attributes, content key and initialization vector the ripper SAL gives, and the
 * signature of the import, and the encoded track is converted into the MQT file. Returns TC_OK, or the result of the
 * call that failed, logged with the line.
 */
tc_result_t make_mqt_file(tc_import_context_t import_context)
{
	mqt_stsd_t stsd;
	u_char eck[16];
	u_char iv[8];
	u_char catb_buf[MQT_ATOM_HEADER_SIZE + MQT_CATB_NUM_ATTRS * MQT_CATB_ATTR_SIZE];
	MqtAttrEnt attrs[MQT_CATB_NUM_ATTRS];
	tc_icv_handle_t icv_handle;
	size_t ekb_size;
	size_t cert_size;
	u_int8_t *p = catb_buf;
	int eck_size;
	int iv_size;
	u_char *ekb;
	u_char *cert;
	tc_icvman_result_t icvman_result;
	mqt_ret_t ret;
	tc_result_t result;
	int line;
	int i;

	memset(&stsd, 0, sizeof(stsd));
	memset(eck, 0, sizeof(eck));
	memset(iv, 0, sizeof(iv));
	memset(catb_buf, 0, sizeof(catb_buf));
	memset(attrs, 0, sizeof(attrs));

	/* The EKB of the import service. */
	if ((icvman_result = open_icv(import_context->service_id, ICV_TYPE_EKB, &icv_handle)) != TC_ICVMAN_OK) {
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto end;
		}
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto end;
	}
	if (get_icv_size(icv_handle, &ekb_size) != TC_ICVMAN_OK) {
		close_icv(icv_handle);
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto end;
	}
	if (ekb_size == 0) {
		close_icv(icv_handle);
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto end;
	}
	if ((ekb = malloc(ekb_size)) == NULL) {
		close_icv(icv_handle);
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto end;
	}
	if ((icvman_result = load_icv(icv_handle, (char *)ekb, &ekb_size)) != TC_ICVMAN_OK) {
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM)
			result = TC_ERR_OUT_OF_MEM;
		else
			result = TC_ERR_SYSTEM_DATA;
		close_icv(icv_handle);
		line = __LINE__;
		goto free_ekb;
	}
	if (close_icv(icv_handle) != TC_ICVMAN_OK) {
		close_icv(icv_handle);
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto free_ekb;
	}

	/* The certificate of the import service. */
	if ((icvman_result = open_icv(import_context->service_id, ICV_TYPE_CERT, &icv_handle)) != TC_ICVMAN_OK) {
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto free_ekb;
		}
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto free_ekb;
	}
	if (get_icv_size(icv_handle, &cert_size) != TC_ICVMAN_OK) {
		close_icv(icv_handle);
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto free_ekb;
	}
	if (cert_size == 0) {
		close_icv(icv_handle);
		result = TC_ERR_SERVICE_UNKNOWN;
		line = __LINE__;
		goto free_ekb;
	}
	if ((cert = malloc(cert_size)) == NULL) {
		close_icv(icv_handle);
		result = TC_ERR_OUT_OF_MEM;
		line = __LINE__;
		goto free_ekb;
	}
	if ((icvman_result = load_icv(icv_handle, (char *)cert, &cert_size)) != TC_ICVMAN_OK) {
		if (icvman_result == TC_ICVMAN_ERR_OUT_OF_MEM)
			result = TC_ERR_OUT_OF_MEM;
		else
			result = TC_ERR_SYSTEM_DATA;
		close_icv(icv_handle);
		line = __LINE__;
		goto free_cert;
	}
	if (close_icv(icv_handle) != TC_ICVMAN_OK) {
		close_icv(icv_handle);
		result = TC_ERR_SYSTEM_DATA;
		line = __LINE__;
		goto free_cert;
	}

	if ((result = mqt_stsd_set1(&stsd, import_context->quality, ekb, ekb_size, cert, cert_size)) != TC_OK) {
		line = __LINE__;
		goto free_cert;
	}

	/* The content attributes: the atom is written empty, the ripper SAL fills it and it is read back. */
	stsd.catb.size = MQT_ATOM_HEADER_SIZE;
	stsd.catb.type = MQT_TYPE_CATB;
	stsd.catb.NumberOfEntries = MQT_CATB_NUM_ATTRS;
	stsd.catb.AttrList = attrs;
	attrs[0].base.type = MQT_ATTR_A000;
	attrs[1].base.type = MQT_ATTR_A001;
	memset(attrs[1].base.data, 0, 8);
	attrs[2].base.type = MQT_ATTR_A002;
	attrs[3].base.type = MQT_ATTR_A017;
	attrs[4].base.type = MQT_ATTR_A022;
	for (i = 0; i < MQT_CATB_NUM_ATTRS; i++) {
		attrs[i].base.size = MQT_CATB_ATTR_SIZE;
		stsd.catb.size += attrs[i].base.size;
	}
	if (mqtWriteAttributeAtom(0, &p, &stsd.catb) != MQT_RET_OK) {
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto free_cert;
	}
	p = catb_buf;
	if ((result = tc_error_map(rip_get_content_attr(&import_context->content_attr, catb_buf, &stsd.catb.size, eck,
	                               &eck_size, iv, &iv_size),
	         NULL))
	    != TC_OK) {
		line = __LINE__;
		goto free_cert;
	}
	if ((result = do_complete(import_context)) != TC_OK) {
		line = __LINE__;
		goto free_cert;
	}
	if ((ret = mqtGetAttributeAtom(&stsd.catb, &p)) != MQT_RET_OK) {
		if (ret == MQT_RET_MALLOC_FAILED) {
			result = TC_ERR_OUT_OF_MEM;
			line = __LINE__;
			goto free_cert;
		}
		result = TC_ERR_MQT_IO;
		line = __LINE__;
		goto free_cert;
	}

	if ((result = mqt_stsd_set2(&stsd, eck, eck_size, iv, iv_size, import_context->sig, import_context->sig_size))
	    != TC_OK) {
		line = __LINE__;
		goto free_catb;
	}
	if (tc_lseek_set(import_context->tmp_fd, 0) == -1) {
		result = TC_ERR_FATAL;
		line = __LINE__;
		goto free_catb;
	}
	if ((result = mqt_conv_enc_at3_to_mqt(import_context->tmp_fd, &stsd, import_context->mqt_fd,
	         import_context->quality))
	    != TC_OK) {
		line = __LINE__;
		goto free_catb;
	}
	mqtFreeAttributeAtom(&stsd.catb);
	free(ekb);
	free(cert);
	mqt_stsd_free(&stsd);
	return TC_OK;

free_catb:
	mqtFreeAttributeAtom(&stsd.catb);
free_cert:
	free(cert);
free_ekb:
	free(ekb);
end:
	write_log(TC_LOG_ERR, TC_RESULT_LOG_FORMAT, __FUNCTION__, result, line);
	return result;
}
