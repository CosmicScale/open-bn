/*
 * The AV/C commands of the Net MD recorders (AVC.c): the descriptors and info blocks of the disc subunit, the
 * transport and edit commands, and the secure session of a check-out behind NetMDSendRecv. Each returns nonzero
 * on success. The callers pass the descriptors as int; AVC.c, which does not include this header, takes them as
 * short.
 */
#ifndef AVC_H
#define AVC_H

#include "NetMDAPI.h"

#ifdef __cplusplus
extern "C" {
#endif

int OpenDescriptorToRead(int fd, int descriptor);
int OpenDescriptorToWrite(int fd, int descriptor);
int CloseDescriptor(int fd, int descriptor);
int OpenDiscSubunitStatusDescriptorToRead(int fd);
int CloseDiscSubunitStatusDescriptor(int fd);
int ReadAVObjectTypeSpecificCapacityInfoBlock(int fd, NETMD_CAPACITY *capacity);
int ReadInfoBlockForDiscTitle(int fd, char *name, int kind);
int ReadInfoBlockForCharacterCode(int fd, unsigned char *code, int kind);
int ReadDiscRecordableInformation(int fd, int *protect);
int WriteInfoBlockForDiscTitle(int fd, char *name, unsigned short length, int descriptor, unsigned char charset);
int WriteInfoBlockForCharacterCode(int fd, unsigned char code, int descriptor);
int ReadCurrentTotalNumberOfItemsInfoBlock(int fd, int *count);
int ReadInfoBlockForAudioTrackTitle(int fd, int descriptor, int track, char *title, int *lp);
int ReadInfoBlockForAudioRecordingParameter(int fd, int descriptor, int track, NETMD_ATTR *attr);
int ReadInfoBlockForSizeIndicator(int fd, int descriptor, int track, NETMD_ATTR *attr);
int ReadInfoBlockForTrackAttributes(int fd, int descriptor, int track, NETMD_ATTR *attr);
int ReadMediaAndEditStatusInfoBlock(int fd, int *count);
int ReadPlugConfigurationInfoBlock(int fd, unsigned char *format, unsigned char *mono, unsigned char *unknown);
int ReadOperatingModeInfoBlock(int fd, int *mode);
int WriteInfoBlockForAudioTrackTitle(int fd, int descriptor, int track, char *title, unsigned short length, int format,
    unsigned char charset);
int NetMDSearchAudioTrack(int fd, int track);
int NetMDPlayAudio(int fd, unsigned char mode);
int ReadCurrentPositionIndicatorInfoBlock(int fd, int *track, int *position);
int NetMDPower(int fd, int on, int control);
int EraseAudioTrack(int fd, int track);
int NetMDAllDelete(int fd);
int Stop(int fd, unsigned char record);
int NetMDExclusiveLogIn(int fd, unsigned char priority);
int NetMDGetHashID(int fd, int track, unsigned char *hash);
int NetMDTerminate(int fd, unsigned char mode);
int NetMDSendRecv(int fd, int command, void *data, int size, void *recv_data, int recv_size);

#ifdef __cplusplus
}
#endif

#endif /* AVC_H */
