/**************************************************************************
*         S M A Technologie AG, 34266 Niestetal
***************************************************************************
*
*  serial_posix.c:
*  Implementation of an YASDI serial driver for all POSIX/UNIX systems
*  (Linux, MacOSX, Solaris, ...)
*
***************************************************************************
*  PREFIX : -
***************************************************************************
*  STATUS : rfc
***************************************************************************
*  REMARKS: -
***************************************************************************
*
*  HISTORY:
*
*  XXX DD.MM.JJ DESCRIPTION
*  ----------------------------------------------------------------------
*  H.Pruessing 20.02.2007 Creation of File
*
*  $Log: src/driver/serial_posix.c  $
*  Revision 1.13 2009/12/14 14:15:53CET Heiko Pruessing (pruessing) 
*  remove some compiler warnings
*  Revision 1.12 2009/12/14 08:23:57CET Heiko Pruessing (pruessing) 
*  V1.8.1Build8
*  Revision 1.11 2009/10/13 16:40:44CEST Heiko Pruessing (pruessing) 
*  div changes YASDI 1.8.1 Build 7
*  Revision 1.10 2009/02/25 10:47:36CET Heiko Pr�ssing (pruessing) 
*  1.8.1 build 1
*  Revision 1.9 2008/08/13 13:39:11CEST Heiko Pr�ssing (pruessing) 
*  .
*  Revision 1.8 2008/04/07 10:37:05CEST Heiko Prssing (pruessing) 
*  .
*  Revision 1.7 2007/10/26 14:22:54CEST Heiko Prssing (pruessing) 
*  RS485 Bug in serial linux
*  Revision 1.6 2007/10/19 15:45:42CEST Heiko Prssing (pruessing) 
*  Revision 1.6 2007/10/19 15:45:42CEST Heiko Pr?ssing (pruessing) 
*  .
*  Revision 1.5 2007/10/19 15:41:33CEST Heiko Prüssing (pruessing) 
*  changed TNetBuffer to TNetpacket
*  Revision 1.4 2007/06/27 14:43:46CEST Heiko Prüssing (pruessing) 
*  divs: changed "struct TDevice" to "TDevice" usage...
*  Revision 1.3 2007/03/06 11:41:24GMT+01:00 Heiko Prï¿½ssing (pruessing) 
*  cast warning
*  Revision 1.2 2007/03/01 13:04:54GMT+01:00 Heiko Pruessing (pruessing) 
*  Concurrent SMA Data Master
*
***************************************************************************
*
*  TODO: -
*
***************************************************************************/



/**************************************************************************
***** INCLUDES ************************************************************
***************************************************************************/

#include "os.h"
#include "debug.h"
#include "smadef.h"
#include "repository.h"
#include "device.h"
#include "driver_layer.h"
#include <aio.h>
#include "serial_posix.h"
#include "copyright.h"
#include "version.h"
#include <stdio.h>
#include <poll.h>
#include <time.h>
#include <errno.h>




/**************************************************************************
***** LOCAL - Prototyps ***********************************************
***************************************************************************/

void serial_close(int fd);
BOOL serial_reopen(TDevice * dev); 
void serial_modemstatus_set(TDevice * dev, DWORD flags);
DWORD serial_modem_get_status(TDevice * dev, DWORD flags);
void serial_modemstatus_clr(TDevice * dev, DWORD flags);
char * serial_decode_posix_error(int errcode);

void serial_writeAsync(TDevice * dev, 
                       struct TNetPacket * frame,
                       DWORD DriverDeviceHandle, 
                       TDriverSendFlags flags);

int (*RegisterDevice)(TDevice * newdev);
static struct TSerialPosixPriv *instances;


/**************************************************************************
***** Global Variables  ***************************************************
***************************************************************************/

int dBytesReadTotal = 0;

/**************************************************************************
***** Global Constants ****************************************************
**************************************************************************/

static BYTE bPowerlineSyncPre []={0xaa,0xaa};
static BYTE bPowerlineSyncPost[]={0x55,0x55};


/**************************************************************************
***** MACROS  *************************************************************
***************************************************************************/

#define SET_DTR(f)    serial_modemstatus_set (f,  TIOCM_DTR)
#define SET_RTS(f)    serial_modemstatus_set (f,  TIOCM_RTS)
#define CLR_RTS(f)    serial_modemstatus_clr (f,  TIOCM_RTS)
#define CLR_DTR(f)    serial_modemstatus_clr (f,  TIOCM_DTR)
#define IS_DCD_SET(f) serial_modem_get_status(f,  TIOCM_CD )

#define CREATE_VAR_THIS(d,interface) interface this = (void*)((d)->priv)

#if 1 == USING_POSIX_AIO
void aio_completion_handler( sigval_t sigval );
#endif


/**************************************************************************
***** IMPLEMENTATION ******************************************************
***************************************************************************/




/**************************************************************************
   Description   : Open this device
   Parameter     : dev Instance pointer of Bus driver
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 17.08.2000, 1.0, Created
                   Pruessing, 12.09.2000, 1.1, erweitert
**************************************************************************/
/* Opt-in trace of bytes returned by POSIX read/write, before protocol parsing. */
static void serial_trace(struct TSerialPosixPriv *priv, const char *direction,
                         const BYTE *data, size_t len)
{
   if (!priv->traceBytes) return;
   while (len) {
      size_t count = len > 32 ? 32 : len;
      char hex[32 * 3 + 1];
      size_t i;
      for (i = 0; i < count; ++i)
         snprintf(hex + i * 3, sizeof(hex) - i * 3, "%02x ", (unsigned)data[i]);
      fprintf(stderr, "Serial %s %s %zu bytes: %s\n", priv->cPort, direction, count, hex);
      data += count;
      len -= count;
   }
}

SHARED_FUNCTION BOOL serial_open(TDevice * dev)
{
   struct termios options;
   speed_t rate;
   const char *operation = "open";
   CREATE_VAR_THIS(dev, struct TSerialPosixPriv *);

   if (dev->DeviceState == DS_ONLINE && this->fd >= 0)
      return TRUE;
   BOOL retrying = dev->DeviceState == DS_RECONNECTING;
   if (retrying)
   {
      struct timespec now;
      if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return FALSE;
      if (now.tv_sec < this->nextRetry.tv_sec ||
          (now.tv_sec == this->nextRetry.tv_sec && now.tv_nsec < this->nextRetry.tv_nsec))
         return FALSE;
      this->nextRetry = now;
      this->nextRetry.tv_sec++;
   }
   dev->DeviceState = retrying ? DS_RECONNECTING : DS_OFFLINE;
   if (this->fd >= 0) close(this->fd);
   this->fd = -1;
   switch (this->dBaudrate)
   {
      case 57600: rate = B57600; break;
      case 38400: rate = B38400; break;
      case 19200: rate = B19200; break;
      case 9600: rate = B9600; break;
      case 4800: rate = B4800; break;
      case 2400: rate = B2400; break;
      case 1200: rate = B1200; break;
      case 600: rate = B600; break;
      case 300: rate = B300; break;
      case 150: rate = B150; break;
      case 110: rate = B110; break;
      default:
         fprintf(stderr, "Serial %s: unsupported baud rate %u\n", this->cPort, (unsigned)this->dBaudrate);
         return FALSE;
   }
   this->fd = open(this->cPort, O_RDWR | O_NOCTTY | O_NONBLOCK);
   if (this->fd < 0) goto fail;
   operation = "tcgetattr";
   if (tcgetattr(this->fd, &options) < 0) goto fail;
   cfmakeraw(&options);
   options.c_iflag &= ~(IXON | IXOFF | IXANY);
   options.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
   options.c_cflag |= CLOCAL | CREAD | CS8;
   options.c_cc[VMIN] = 0;
   options.c_cc[VTIME] = 0;
   operation = "cfsetspeed";
   if (cfsetispeed(&options, rate) < 0 || cfsetospeed(&options, rate) < 0) goto fail;
   operation = "tcsetattr";
   if (tcsetattr(this->fd, TCSANOW, &options) < 0) goto fail;
   dev->DeviceState = DS_ONLINE;
   if (this->traceBytes)
      fprintf(stderr, "Serial %s: opened at %u baud (8N1)\n",
              this->cPort, (unsigned)this->dBaudrate);
   return TRUE;
fail:
   {
      int saved = errno;
      if (this->fd >= 0) close(this->fd);
      this->fd = -1;
      fprintf(stderr, "Serial %s: %s failed: %s (errno=%d)\n",
              this->cPort, operation, strerror(saved), saved);
   }
   return FALSE;
}


/**************************************************************************
   Description   : Close Bus Driver
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
SHARED_FUNCTION void serial_release(TDevice * dev)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   if (this->fd >=0)
   {
      close(this->fd);
      this->fd = -1;
   }

   /* device in state offline now */
   dev->DeviceState = DS_OFFLINE;
}


/**************************************************************************
   Description   : Wait until Powerline or RS485 Bus is free
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
void serial_wait_bus_free(TDevice * dev)
{
   int iCnt = 0;
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);
   /*
    * Wait on RS485/Powerline from 85ms to 115ms
	* Get state of Line free from DCD line (RS485-Piggyback, SMAPowerline modem)
	*/
   if (SERMT_POWERLINE == this->media)
   {
      do
	   {
	     iCnt = 0;
		 while(IS_DCD_SET( dev ))
		 {
         // already wait 1000 ms
         if ( iCnt > 1005 )
			{
			   //The time for one transmission => 1000ms maximum
			   //If the line is more than 1000ms set, something is wrong. Maybe an SBC is connected
            YASDI_DEBUG((VERBOSE_HWL,"Serial: Error in Bus Arbitration. Maybe an SunnyBoyControl is connected?\n"));
			   return;
			}

			//wait for silence 
		 	os_thread_sleep(5); 
            iCnt += 5;
		 }

		  // wait random time between 85 and 115ms
	     os_thread_sleep( 85 + os_rand(0,7)*5);
	  }
	  while(IS_DCD_SET( dev )); //is bus now free???
   }

   return;
}


/**************************************************************************
   Description   : Prepare Bus for receiving data
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
SHARED_FUNCTION void serial_prepare_recv(TDevice * dev)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   switch(this->media)
   {
      case SERMT_RS485:
      case SERMT_POWERLINE:

         //HP: 26.10.07: FEP-Problem: RS485-Umschaltung fehlerhaft            
         tcdrain(this->fd);

         os_thread_sleep(5);
         CLR_RTS(dev);
         SET_DTR(dev);
         break;

      case SERMT_RS232:
	  default:
         break;
   }
}

/**************************************************************************
   Description   : Prepare Bus for sending data
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
void serial_prepare_send(TDevice * dev)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   switch( this->media )
   {
      case SERMT_POWERLINE:
      case SERMT_RS485:           
         SET_RTS(dev);  
         CLR_DTR(dev);  
         os_thread_sleep(5);
         break;

      case SERMT_RS232:
      default:
         break;
   }
}



/**************************************************************************
   Description   : Write data to bus
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
SHARED_FUNCTION void serial_write(TDevice * dev, 
                                  struct TNetPacket * frame,
                                  DWORD DriverDeviceHandle, 
                                  TDriverSendFlags flags)
{
   DWORD dBytesSend = 0;

   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);


   //check if device is in wrong state
   if ( dev->DeviceState != DS_ONLINE )
   {
      YASDI_DEBUG((VERBOSE_HWL,"Serial: Nothing send. Bus driver '%s' is offline.\n", dev->cName ));
	   return;
   }

   //Wait until bus is free
   serial_wait_bus_free(dev);

   //prepare to send
   serial_prepare_send(dev);

   //On powerline mode set "sync mark" before and after packet 
   if (this->media == SERMT_POWERLINE)
   {
      TNetPacket_AddHead(frame, bPowerlineSyncPre ,sizeof(bPowerlineSyncPre));
      TNetPacket_AddTail(frame, bPowerlineSyncPost,sizeof(bPowerlineSyncPost));
   }

   // Never replay a partially transmitted frame after reconnecting.
   {
      BYTE *framedata = NULL;
      WORD framedatasize = 0;
      FOREACH_IN_BUFFER(frame, framedata, &framedatasize)
      {
         size_t offset = 0;
         int retries = 0;
         while (offset < framedatasize)
         {
            ssize_t n = write(this->fd, framedata + offset, framedatasize - offset);
            if (n > 0) {
               serial_trace(this, "TX", framedata + offset, (size_t)n);
               offset += n; dBytesSend += n; retries = 0; continue;
            }
            if (n < 0 && errno == EINTR && ++retries < 20) continue;
            if (n == 0 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)))
            {
               struct pollfd pfd = {this->fd, POLLOUT, 0};
               int ready = poll(&pfd, 1, 200);
               if (ready > 0 && (pfd.revents & POLLOUT) && ++retries < 20) continue;
               if (ready < 0 && errno == EINTR && ++retries < 20) continue;
            }
            fprintf(stderr, "Serial %s: incomplete write; dropping frame\n", this->cPort);
            this->dBytesSendTotal += dBytesSend;
            serial_prepare_recv(dev);
            serial_reopen(dev);
            return;
         }
      }
   }
   this->dBytesSendTotal += dBytesSend;
   serial_prepare_recv(dev);
}


/**************************************************************************
*
* NAME        : serial_reopen
*
* DESCRIPTION : description
*
*
***************************************************************************
*
* IN     : struct TDevice * dev
*
* OUT    : ---
*
* RETURN : BOOL
*
* THROWS : ---
*
**************************************************************************/
BOOL serial_reopen(TDevice * dev)
{
   CREATE_VAR_THIS(dev, struct TSerialPosixPriv *);
   serial_release(dev);
   dev->DeviceState = DS_RECONNECTING;
   if (clock_gettime(CLOCK_MONOTONIC, &this->nextRetry) == 0)
      this->nextRetry.tv_sec++;
   return FALSE; /* polling task retries later; never replay a frame */
}


/**************************************************************************
   Description   : Read bytes form serial port as much as possible
   Parameter     : dev = Drivce Instance
                   DestBuffer = pointer to buffer to store bytes in
                   dBufferSize = max size of buffer
   Return-Value  : count of bytes read
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
SHARED_FUNCTION DWORD serial_read(TDevice *dev, BYTE *DestBuffer,
                                  DWORD dBufferSize, DWORD *DriverDevHandle)
{
   CREATE_VAR_THIS(dev, struct TSerialPosixPriv *);
   ssize_t n;
   if (dev->DeviceState != DS_ONLINE || this->fd < 0 || !dBufferSize) return 0;
   if (DriverDevHandle) *DriverDevHandle = 0;
   /* A tty with VMIN=0 can return zero without disconnecting. Poll for
    * hangup/error explicitly so unplugged PTYs and USB adapters recover. */
   struct pollfd pfd = {this->fd, POLLIN, 0};
   if (poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)))
   {
      serial_reopen(dev);
      return 0;
   }
   n = read(this->fd, DestBuffer, dBufferSize);
   if (n > 0) {
      serial_trace(this, "RX", DestBuffer, (size_t)n);
      dBytesReadTotal += n; return (DWORD)n;
   }
   if (n == 0 || errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
   fprintf(stderr, "Serial %s: read failed: %s\n", this->cPort, strerror(errno));
   serial_reopen(dev);
   return 0;
}


/**************************************************************************
   Description   : Setting of modem status bits
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
void serial_modemstatus_set(TDevice * dev, DWORD flags)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   int status = 0;
   if (ioctl(this->fd, TIOCMGET, &status) < 0) return;
   status |= flags;
   if (ioctl(this->fd, TIOCMSET, &status) < 0)
      perror("Serial modem control");
}


/**************************************************************************
   Description   : Clear of modem status bits
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 29.03.2001, 1.0, Created
**************************************************************************/
void serial_modemstatus_clr(TDevice * dev, DWORD flags)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   int status = 0;
   if (ioctl(this->fd, TIOCMGET, &status) < 0) return;
   status &= ~flags;
   if (ioctl(this->fd, TIOCMSET, &status) < 0)
      perror("Serial modem control");
}

DWORD serial_modem_get_status(TDevice * dev, DWORD flags)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);
   int status = 0;

   if (ioctl(this->fd, TIOCMGET, &status) < 0) return 0;

  	return (status & flags);
}


/**************************************************************************
   Description   : Return the "Maximum Transmit Unit" of this
                   bus device. Note that with Powerline you should only send
                   one second and that's why the MTU is much smaller
                   than on RS232/RS485.

   Parameter     : MTU of this driver
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 21.10.2001, 1.0, Created
**************************************************************************/
int serial_GetMTU(TDevice * dev)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   switch(this->media)
   {
      case SERMT_POWERLINE: return 100; break;
      case SERMT_RS232:
      case SERMT_RS485:
      default:              return 255; break;
   }
}


/**************************************************************************
   Description   : Destructor of the bus driver
   Parameter     : dev = Zeiger auf Treiber-Instanz
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 11.04.2001, 1.0, Created
**************************************************************************/
void serial_destroy(TDevice * dev)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   #if (1 == USING_POSIX_AIO)
   //Free the packet buffer
   TNetPacketManagement_FreeBuffer( this->sendframe );
   #endif

   assert( this );
   free( this );
}

/**************************************************************************
*
* NAME        : serial_decode_posix_error
*
* DESCRIPTION : decode an posix error code (from var "errno")
*
*
***************************************************************************
*
* IN     : int errcode
*
* OUT    : ---
*
* RETURN : char *
*
* THROWS : ---
*
**************************************************************************/
char * serial_decode_posix_error(int errcode)
{
   char * code = NULL;
   #ifdef DEBUG
   switch(errcode)
   {
      case EBADF:  code = "EBADF";   break; 
      case EFAULT: code = "EFAULT";  break; 
      case ENOTTY: code = "ENOTTY";  break; 
      case EINVAL: code = "EINVAL";  break; 
      case EFBIG:  code = "EFBIG";   break; 
      case EINTR:  code = "EINTR";   break; 
      case ENOSPC: code = "ENOSPC";  break; 
      case EIO:    code = "EIO";     break; 
      default:     code = "default"; break; 
   }
   #endif   
   return code;
}

/**************************************************************************
   Description   : Device constructor: Create ONE instance of device
   Parameter     : Unit (for identification in profile section)
   Return-Value  : Pointer to instance or zero
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 10.04.2001, 1.0, Created
**************************************************************************/
TDevice * serial_create(DWORD dUnit)
{
   TDevice * interface;
   struct TSerialPosixPriv * priv;

   char cDefaultDev[] = "";
   char cMedia[20];
   char cConfigPath[64];


   /*
   ** Device-Struktur und private Struktur initialisieren
   */
   interface = (void*)malloc(sizeof( TDevice ));
   priv      = (void*)malloc(sizeof( struct TSerialPosixPriv ));

   if (!interface || !priv)
   {
      free(interface);
      free(priv);
      return NULL;
   }
   {
      /*
       * init driver structur
	   */
      memset(interface, 0,sizeof(TDevice));
      memset(priv,0, sizeof(struct TSerialPosixPriv));
      interface->priv = priv;
      interface->DeviceState = DS_OFFLINE;
      priv->fd = -1;
      priv->dBytesSendTotal = 0;

      #if (1 == USING_POSIX_AIO)
      //Init the posix async IO request struct for sending...
      priv->aiocbp = (void*)malloc( sizeof(struct aiocb) );
      if ( priv->aiocbp )
      {
         memset( priv->aiocbp ,0, sizeof(struct aiocb) );
      }
      //We need one packet buffer (this will be sended async)
      priv->sendframe = TNetPacketManagement_GetPacket();
      #endif


      /*
      ** init driver privates
      */
      interface->Open      = serial_open;
      interface->Close     = serial_release;
      interface->Write     = serial_write; 
      interface->Read      = serial_read;
      interface->GetMTU    = serial_GetMTU;

      //Using Posix AIO for sending?
      #if (1 == USING_POSIX_AIO)
      interface->Write     = serial_writeAsync;
      #endif

      snprintf(interface->cName, sizeof(interface->cName),"COM%lu", (unsigned long)dUnit); // bus driver name


      /*
       * Read Settings from configuration
       */
      snprintf(cConfigPath,sizeof(cConfigPath),"%s.Device", interface->cName);

      TRepository_GetElementStr(cConfigPath, cDefaultDev, priv->cPort, sizeof(priv->cPort) );
      YASDI_DEBUG((VERBOSE_HWL, "Device = '%s'\n",priv->cPort));

      /* Baudrate */
      snprintf(cConfigPath,sizeof(cConfigPath),"%s.Baudrate", interface->cName);
      priv->dBaudrate = TRepository_GetElementInt( cConfigPath, 19200 );
      YASDI_DEBUG((VERBOSE_HWL, "Baudrate = %u\n", (unsigned)priv->dBaudrate));

      snprintf(cConfigPath, sizeof(cConfigPath), "%s.TraceBytes", interface->cName);
      priv->traceBytes = TRepository_GetElementInt(cConfigPath, 0) != 0;

      /* Medium: RS232, RS485 or Powerline */
      cMedia[0]=0;
      snprintf(cConfigPath,sizeof(cConfigPath),"%s.Media", interface->cName);
      TRepository_GetElementStr(cConfigPath, "Rs232", cMedia, sizeof(cMedia) );
      if (strcasecmp(cMedia,"RS232")==0)
      	 priv->media = SERMT_RS232;
      if (strcasecmp(cMedia,"RS485")==0)
         priv->media = SERMT_RS485;
      if (strcasecmp(cMedia,"Powerline")==0)
         priv->media = SERMT_POWERLINE;
      YASDI_DEBUG((VERBOSE_HWL, "Media = '%s'\n",cMedia));

      /*
      ** register this new bus device driver in the YASDI core
      */
      if ((*RegisterDevice)(interface) != 0)
      {
         serial_destroy(interface);
         free(interface);
         return NULL;
      }
      priv->owner = interface;
      priv->next = instances;
      instances = priv;
   }

   return interface;
}


/**************************************************************************
   Description   : Erzeugt alle Instanzen des Treibers laut den
                   Einstellungen im Profile '$HOME/.serialprofile'
   Parameter     :
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 11.04.2001, 1.0, Created
**************************************************************************/
void serial_create_all()
{
   int i;

   /*
    * Try to open all driver (read it from configuration)
   ** (COM1 - COM255)
   */
   for(i=0;i<255;i++)
   {
      char ConfigPath[50];
      snprintf(ConfigPath, sizeof(ConfigPath),"COM%d.Device",i);
      // profile exists?
      if (TRepository_GetIsElementExist( ConfigPath))
      {
         serial_create(i);
      }
   }
}


/**************************************************************************
   Description   : Init driver module
   Parameter     : ---
   Return-Value  : == 0 => ok
                   != 0 => Fehler
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 10.04.2001, 1.0, Created
                   Pruessing, 23.06.2001, 1.1, Uebergabe von Repository und
                                               Registrierungsfunktion per
                                               Parameter
**************************************************************************/
int InitYasdiModule( void * RegFuncPtr, TOnDriverEvent eventCallback )
{
   YASDI_DEBUG((VERBOSE_MESSAGE,"YASDI Serial Driver for %s V" LIB_YASDI_VERSION "\n"
                  SMA_COPYRIGHT "\n"
                  "Compile time: " __TIME__  " " __DATE__ "\n\n", 
                  os_GetOSIdentifier()));


   /* store functions for registration... */
   RegisterDevice = RegFuncPtr;

   /*
   ** Create all drivers
   */
   serial_create_all();

   return 0; /* 0 => ok */
}


/**************************************************************************
   Description   : Deinitialisieren des Moduls
   Parameter     : ---
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 10.04.2001, 1.0, Created
**************************************************************************/
void CleanupYasdiModule(void)
{
   while (instances)
   {
      TDevice *dev = instances->owner;
      instances = instances->next;
      serial_release(dev);
      serial_destroy(dev);
      free(dev);
   }
   YASDI_DEBUG((VERBOSE_HWL,"Serial POSIX Driver: bye bye...\n"));
}



#if (1 == USING_POSIX_AIO)
/**************************************************************************
   Description   : Send to serial port using "Posix Async IO"
   Parameter     : ---
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 24.02.2009, 1.0, Created
**************************************************************************/
SHARED_FUNCTION void serial_writeAsync(TDevice * dev, 
                                       struct TNetPacket * frame,
                                       DWORD DriverDeviceHandle, 
                                       TDriverSendFlags flags)
{
   CREATE_VAR_THIS(dev,struct TSerialPosixPriv *);

   //check if device is in wrong state
   if ( dev->DeviceState != DS_ONLINE )
   {
      YASDI_DEBUG((VERBOSE_HWL,"Serial(async): Nothing send. Bus driver '%s' is offline.\n", dev->cName ));
	   return; 
   }

   //an old running async io request must be ended first. 
   //So block here until this is finished.
   //Therefore this implementation can only send ONE packet async
   {
      #define ASYNC_LIST_MAX 1
      struct aiocb * cblist[ASYNC_LIST_MAX];
      cblist[0] = this->aiocbp;
      YASDI_DEBUG((VERBOSE_HWL,"Serial(async): Async Suspend..... %s\n", dev->cName ));
      aio_suspend( cblist, ASYNC_LIST_MAX, NULL );
      YASDI_DEBUG((VERBOSE_HWL,"Serial(async): Async Suspend done..... %s\n", dev->cName ));
   }

   //On powerline mode set "sync mark" before and after packet 
   if (this->media == SERMT_POWERLINE)
   {
      TNetPacket_AddHead(frame, bPowerlineSyncPre ,sizeof(bPowerlineSyncPre));
      TNetPacket_AddTail(frame, bPowerlineSyncPost,sizeof(bPowerlineSyncPost));
   }


   //Das Paket muss hier derzeit kopiert werden, da wird sync senden und
   //der Aufrufer davon derzeit ausgeht, dass das Paket gesendet wurde...
   TNetPacket_Clear( this->sendframe );
   TNetPacket_Copy(this->sendframe, frame);   

   //Wait until bus is free
   serial_wait_bus_free(dev);

   //prepare to send
   serial_prepare_send(dev);


   // transmit all buffer fragments. Warning: work only if the packet contains
   // only one fragment!
   {
      BYTE * framedata = NULL;
      WORD framedatasize = 0;
      FOREACH_IN_BUFFER(this->sendframe, framedata, &framedatasize)
      {
         //Schreibe async...
         this->aiocbp->aio_fildes = this->fd;
         this->aiocbp->aio_buf    = framedata;
         this->aiocbp->aio_nbytes = framedatasize;

         //we wahnt to called by an callback thread...
         this->aiocbp->aio_sigevent.sigev_notify                = SIGEV_THREAD;
         this->aiocbp->aio_sigevent.sigev_notify_function       = aio_completion_handler;
         this->aiocbp->aio_sigevent.sigev_notify_attributes     = NULL;
         this->aiocbp->aio_sigevent.sigev_value.sival_ptr       = dev; //instance pointer to callback function

         //write async...
         if (0 > aio_write( this->aiocbp ))
         {
            YASDI_DEBUG((VERBOSE_HWL, "serial_write: Write error for '%s'\n", dev->cName));
         }
         else
         {
            YASDI_DEBUG((1, "serial_write: async write started for '%s'\n", dev->cName ));
         }
      }
   }
}

//
                                       
/**************************************************************************
   Description   : Callback handler: Called when async write was finished...
   Parameter     : ---
   Return-Value  : ---
   Changes       : Author, Date, Version, Reason
                   ********************************************************
                   PRUESSING, 24.02.2009, 1.0, Created
**************************************************************************/
void serial_aio_completion_handler( sigval_t sigval )
{
   TDevice * dev = (TDevice*)sigval.sival_ptr;
   struct TSerialPosixPriv * this = (struct TSerialPosixPriv*)dev->priv;
   struct aiocb * req = this->aiocbp;

   YASDI_DEBUG((1, "serial: serial_aio_completion_handler called '%s'\n", dev->cName ));

   /* Did the request complete? */
   if (aio_error( req ) == 0) 
   {
      YASDI_DEBUG((1, "serial: aio_write completed successfully for '%s'\n", dev->cName ));

      // Request completed successfully, get the return status 
      aio_return( req );
   }
   else
   {
      YASDI_DEBUG((1, "aio_write NOT completed!\n"));
   }

   /* all sended: prepare to receive */
   serial_prepare_recv(dev);

   /* calculate total send bytes */
   this->dBytesSendTotal += req->aio_nbytes;

   YASDI_DEBUG((1, "serial: serial_aio_completion_handler ended '%s'\n", dev->cName ));
   return;
}
#endif



