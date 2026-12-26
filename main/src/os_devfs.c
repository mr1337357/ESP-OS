#include <sys/types.h>
#include <sys/ioctl.h>

#include "os_wifi.h"

struct i2c_msg
{
    uint16_t addr;
    uint16_t flags;
    uint16_t len;
    uint8_t *buf;
};

struct i2c_rdwr_ioctl_data
{
	struct i2c_msg *msgs;	/* pointers to i2c_msgs */
	int nmsgs;			/* number of i2c_msgs */
};

#define DEVFS_NUM_FD  20

#define _IOCTL(x,y) (long)((x<<8)|(y<<0))

#define GPIO_IOCTL 'g'

#define GPIO_IOCTL_SET_MODE _IOCTL(GPIO_IOCTL,1)
#define GPIO_IOCTL_GET_MODE _IOCTL(GPIO_IOCTL,2)
#define GPIO_IOCTL_SET_PUPD _IOCTL(GPIO_IOCTL,3)
#define GPIO_IOCTL_GET_PUPD _IOCTL(GPIO_IOCTL,4)
#define GPIO_IOCTL_EDGEMODE _IOCTL(GPIO_IOCTL,5)

#define I2C_IOCTL 'i'
#define I2C_IOCTL_SET_SLAVE _IOCTL(I2C_IOCTL,1)
#define I2C_IOCTL_RDWR      _IOCTL(I2C_IOCTL,2)

#define I2C_M_TEN       0x0010  /* this is a ten bit chip address */
#define I2C_M_RD        0x0001  /* read data, from slave to master */
#define I2C_M_STOP      0x8000  /* if I2C_FUNC_PROTOCOL_MANGLING */
#define I2C_M_NOSTART       0x4000  /* if I2C_FUNC_NOSTART */
#define I2C_M_REV_DIR_ADDR  0x2000  /* if I2C_FUNC_PROTOCOL_MANGLING */
#define I2C_M_IGNORE_NAK    0x1000  /* if I2C_FUNC_PROTOCOL_MANGLING */
#define I2C_M_NO_RD_ACK     0x0800  /* if I2C_FUNC_PROTOCOL_MANGLING */
#define I2C_M_RECV_LEN      0x0400  /* length will be first received byte */

#include "esp_vfs.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"

#define CONFIG_NUM_GPIOCHIP ((CONFIG_NUM_GPIO+31)>>5)

#define HANDLE_IS_NONE 0
#define HANDLE_IS_GPIO 1
#define HANDLE_IS_I2C  2
#define HANDLE_IS_SPI  3
#define HANDLE_IS_WIFI 4

extern i2c_master_bus_handle_t i2c_handle_0;
extern i2c_master_dev_handle_t i2c_dev_handle_0;
extern i2c_master_bus_handle_t i2c_handle_1;
extern i2c_master_dev_handle_t i2c_dev_handle_1;

typedef struct
{
    int edgeMode;
    SemaphoreHandle_t mtx;
} gpio_info;

typedef struct
{
    int cs_pin;
    char spimode;
    uint32_t khz;
} spi_info;

typedef struct
{
    uint16_t address;
} i2c_info;


typedef struct 
{
    int inuse;
    int type;
    int index;
    union 
    {
        gpio_info ginfo;
        spi_info sinfo;
        i2c_info iinfo;
    };

} fd_ctx;

fd_ctx fd_context[DEVFS_NUM_FD];

typedef struct 
{
    DIR dirp;
    uint32_t flags;
    int index;
}   expanded_dirp;

esp_vfs_select_sem_t gpio_select_sem;
fd_set gpio_readfds_in;
fd_set *gpio_readfds_out;

int os_devfs_fd_nextcontext()
{
    int i;
    for(i=0;i<DEVFS_NUM_FD;i++)
    {
        if(!fd_context[i].inuse)
        {
            return i;
        }
    }
    return -1;
}

ssize_t os_devfs_gpio_write(int fd, const void *data, size_t size)
{
    if(fd_context[fd].index < 0 || fd_context[fd].index >= CONFIG_NUM_GPIO)
    {
        return -1;
    }
    if(data == NULL)
    {
        return -1;
    }
    if(size)
    {
        if((*(uint8_t *)data) == '0')
        {
            gpio_set_level(fd_context[fd].index, 0);
        }
        else
        {
            gpio_set_level(fd_context[fd].index, 1);
        }
        return 1;
    }
    return 0;
}

ssize_t os_devfs_write(void* p, int fd, const void *data, size_t size)
{
    if(fd < 0 || fd >= DEVFS_NUM_FD)
    {
        return -1;
    }
    if(fd_context[fd].inuse == 0)
    {
        return -1;
    }
    switch(fd_context[fd].type)
    {
        case HANDLE_IS_GPIO:
            return os_devfs_gpio_write(fd, data, size);
            break;
    }
    return 0;
}

ssize_t os_devfs_gpio_read(int fd, void *dst, size_t size)
{
    if(fd_context[fd].index < 0 || fd_context[fd].index >= CONFIG_NUM_GPIO)
    {
        return -1;
    }
    if(fd_context[fd].ginfo.edgeMode != GPIO_INTR_DISABLE)
    {
        xSemaphoreTake(fd_context[fd].ginfo.mtx,portMAX_DELAY);
    }
    if(size)
    {
        if(gpio_get_level(fd_context[fd].index))
        {
            *(uint8_t *)dst = '1';
        }
        else
        {
            *(uint8_t *)dst = '0';
        }
        return 1;
    }
    return 0;
}

ssize_t os_devfs_read(void* ctx, int fd, void * dst, size_t size)
{
    if(fd < 0 || fd >= DEVFS_NUM_FD)
    {
        return -1;
    }
    if(fd_context[fd].inuse == 0)
    {
        return -1;
    }
    switch(fd_context[fd].type)
    {
        case HANDLE_IS_GPIO:
            return os_devfs_gpio_read(fd, dst, size);
            break;
        case HANDLE_IS_I2C:
            //return os_devfs_i2c_read(fd, dst, size);
            break;
    }
    return 0;
}

int os_devfs_gpio_open(const char *name, int flags, int mode)
{
    int gpionum = 0;
    int fd;
    sscanf(&name[5],"%d",&gpionum);
    if(gpionum < 0 || gpionum >= CONFIG_NUM_GPIO)
    {
        return -1;
    }
    fd = os_devfs_fd_nextcontext();
    if(fd < 0)
    {
        return -1;
    }
    fd_context[fd].inuse = 1;
    fd_context[fd].type = HANDLE_IS_GPIO;
    fd_context[fd].index = gpionum;
    fd_context[fd].ginfo.mtx = xSemaphoreCreateMutex();
    return fd;
}

int os_devfs_spi_open(const char *path, int flags, int mode)
{
    int device;
    int cs;
    int fd;
    int cspin = -1;
    sscanf(&path[7],"%d.%d",&device,&cs);
    if(device < 0 || device > CONFIG_NUM_SPI)
    {
        return -1;
    }
#if CONFIG_NUM_SPI >= 1
    if(device == 0 && (cs < 0 || cs > CONFIG_SPI_0_NUMCS))
    {
        return -1;
    }
    switch(cs)
    {
#if CONFIG_SPI_0_NUMCS > 0
        case 0:
            cspin = CONFIG_SPI_0_CS_0;
            break;
#endif
#if CONFIG_SPI_0_NUMCS > 1
        case 1:
            cspin = CONFIG_SPI_0_CS_1;
            break;
#endif
#if CONFIG_SPI_0_NUMCS > 2
        case 2:
            cspin = CONFIG_SPI_0_CS_2;
            break;
#endif
        default:
            cspin = -1;
    }
#endif
#if CONFIG_NUM_SPI >= 2
    if(device == 1 && (cs < 0 || cs > CONFIG_SPI_1_NUMCS))
    {
        return -1;
    }
    switch(cs)
    {
#if CONFIG_SPI_1_NUMCS > 0
        case 0:
            cspin = CONFIG_SPI_1_CS_0;
            break;
#endif
#if CONFIG_SPI_1_NUMCS > 1
        case 1:
            cspin = CONFIG_SPI_1_CS_1;
            break;
#endif
#if CONFIG_SPI_1_NUMCS > 2
        case 2:
            cspin = CONFIG_SPI_1_CS_2;
            break;
#endif
        default:
            cspin = -1;
    }
#endif
    fd = os_devfs_fd_nextcontext();
    if(fd < 0)
    {
        return -1;
    }
    fd_context[fd].inuse = 1;
    fd_context[fd].type = HANDLE_IS_SPI;
    fd_context[fd].index = device;
    fd_context[fd].sinfo.cs_pin = cspin;
    printf("spidev %d.%d\n",device,cs);
    return fd;
}

int os_devfs_i2c_open(const char *path, int flags, int mode)
{
    int fd;
    int device;
    sscanf(&path[5],"%d",&device);
    if(device < 0 || device >= CONFIG_NUM_I2C)
    {
        return -1;
    }
    fd = os_devfs_fd_nextcontext();
    fd_context[fd].inuse = 1;
    fd_context[fd].index = device;
    fd_context[fd].type = HANDLE_IS_I2C;
    fd_context[fd].iinfo.address = 0;
    return fd;
}

int os_devfs_open(void* ctx, const char * path, int flags, int mode)
{
    int fd = -1;
    if(!strncmp(path,"/gpio",strlen("/gpio")))
    {
        fd = os_devfs_gpio_open(path, flags, mode);
    }
    if(!strncmp(path,"/spidev",strlen("/spidev")))
    {
        fd = os_devfs_spi_open(path, flags, mode);
    }
    if(!strncmp(path,"/i2c-",strlen("/i2c-")))
    {
        fd = os_devfs_i2c_open(path, flags, mode);
    }
    if(!strcmp(path,"/wifi"))
    {
        fd = os_devfs_fd_nextcontext();
        if(fd >= 0)
        {
            fd_context[fd].inuse = 1;
            fd_context[fd].type = HANDLE_IS_WIFI;
        }
    }
    return fd;
}

int os_devfs_close(void* ctx, int fd)
{
    if(fd<0 || fd >= DEVFS_NUM_FD)
    {
        return -1;
    }
    fd_context[fd].inuse = 0;
    if(fd_context[fd].type == HANDLE_IS_GPIO)
    {
        vSemaphoreDelete(fd_context[fd].ginfo.mtx);
    }
    return 0;
}

DIR *os_devfs_opendir(void* ctx, const char* name)
{
    expanded_dirp *pdir;
    if(strcmp(name,"/"))
    {
        return 0;
    }
    pdir = malloc(sizeof(expanded_dirp));
    pdir->index = 0;
    pdir->flags = HANDLE_IS_GPIO;
    return (DIR *)pdir;
}


struct dirent *os_devfs_readdir(void *ctx, DIR *pdir)
{
    int rv = 0;
    expanded_dirp *epdir;
    static struct dirent dent;
    epdir = (expanded_dirp *)pdir;

    dent.d_ino = 0;
    dent.d_type = DT_REG;
    if(epdir->flags == HANDLE_IS_GPIO)
    {
        if(epdir->index >= CONFIG_NUM_GPIO)
        {
            epdir->index = 0;
            epdir->flags = HANDLE_IS_I2C;
        }
        else
        {
            sprintf(dent.d_name,"gpio%d",epdir->index);
            epdir->index++;
            rv = 1;
        }
    }
    if(epdir->flags == HANDLE_IS_I2C)
    {
        if(epdir->index == CONFIG_NUM_I2C)
        {
            epdir->index = 0;
            epdir->flags = HANDLE_IS_SPI;
        }
        else
        {
            sprintf(dent.d_name,"i2c-%d",epdir->index);
            epdir->index++;
            rv = 1;
        }
    }
    if(epdir->flags == HANDLE_IS_SPI)
    {
        if(epdir->index == CONFIG_SPI_0_NUMCS + CONFIG_SPI_1_NUMCS)
        {
            epdir->index = 0;
            epdir->flags = HANDLE_IS_WIFI;
        }
        else
        {
            if(epdir->index < CONFIG_SPI_0_NUMCS)
            {
                sprintf(dent.d_name,"spidev0.%d",epdir->index);
            }
            else
            {
                sprintf(dent.d_name,"spidev1.%d",epdir->index-CONFIG_SPI_0_NUMCS);
            }
            epdir->index++;
            rv = 1;
        }
    }
    if(epdir->flags == HANDLE_IS_WIFI)
    {
        if(epdir->index == 0)
        {
            sprintf(dent.d_name,"wifi");
            epdir->index++;
            rv = 1;
        }
        else
        {
            epdir->index = 0;
            epdir->flags = HANDLE_IS_NONE;
        }

    }
    if(rv > 0)
    {
        return &dent;
    }
    return 0;
}

int  os_devfs_closedir(void *ctx, DIR *pdir)
{
    if(pdir == NULL)
    {
        return -1;
    }
    free(pdir);
    return 0;
}

void gpio_isr_handler(void* arg)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    int pin = (int)arg;
    int i;
    for(i=0;i<DEVFS_NUM_FD;i++)
    {
        if(fd_context[i].inuse && fd_context[i].type == HANDLE_IS_GPIO && fd_context[i].index == pin)
        {
            xSemaphoreGiveFromISR(fd_context[i].ginfo.mtx,&xHigherPriorityTaskWoken);
            if(FD_ISSET(i,&gpio_readfds_in))
            {
                FD_SET(i,gpio_readfds_out);
                esp_vfs_select_triggered_isr(gpio_select_sem, &xHigherPriorityTaskWoken);
            }
        }
    }
}

int os_devfs_gpio_ioctl(int fd, int cmd, va_list args)
{
    unsigned int *arg;
    if(fd < 0 || fd >= DEVFS_NUM_FD || !fd_context[fd].inuse)
    {
        return -1;
    }
    arg = va_arg(args, unsigned int *);
    if(arg == NULL)
    {
        return -1;
    }
    switch(cmd)
    {
        case GPIO_IOCTL_SET_MODE:
            gpio_set_direction(fd_context[fd].index,*arg);
            break;
        case GPIO_IOCTL_GET_MODE:
            //gpio_get_direction(fd_context[fd].index);
            return -1;
            break;
        case GPIO_IOCTL_SET_PUPD:
            gpio_set_pull_mode(fd_context[fd].index,*arg);
            break;
        case GPIO_IOCTL_EDGEMODE:
            fd_context[fd].ginfo.edgeMode = *arg;
            gpio_set_intr_type(fd_context[fd].index, fd_context[fd].ginfo.edgeMode);
            if(fd_context[fd].ginfo.edgeMode == GPIO_INTR_DISABLE)
            {
                gpio_isr_handler_remove(fd_context[fd].index);
            }
            else
            {
                gpio_isr_handler_add(fd_context[fd].index, gpio_isr_handler, (void *)fd_context[fd].index);
            }
            break;
        default:
            return -1;
            break;

    }
    return 0;
}

int os_devfs_i2c_rdwr(int fd, struct i2c_rdwr_ioctl_data *data)
{
    i2c_operation_job_t i2c_ops[5];
    int op = 0;
    int i;
    i2c_master_dev_handle_t active_dev;
    struct i2c_msg *msg;
    uint8_t address;
    if(data == NULL)
    {
        return -1;
    }
    if(fd_context[fd].index == 0)
    {
        active_dev = i2c_dev_handle_0;
    }
    else if(fd_context[fd].index == 1)
    {
        active_dev = i2c_dev_handle_1;
    }
    else
    {
        return -1;
    }
    //i2c_ops[op++].command = I2C_MASTER_CMD_START;
    //i2c_master_execute_defined_operations(active_dev, i2c_ops, op, -1);
    for(i=0;i<data->nmsgs;i++)
    {
            op = 0;
        msg = &data->msgs[i];
        i2c_ops[op++].command = I2C_MASTER_CMD_START;
        if(!(msg->flags & I2C_M_NOSTART))
        {
            address = (msg->addr << 1) | (msg->flags & I2C_M_RD);
            i2c_ops[op].command = I2C_MASTER_CMD_WRITE;
            i2c_ops[op].write.ack_check = 0;
            i2c_ops[op].write.data = &address;
            i2c_ops[op].write.total_bytes = 1;
            op++;
        }
        if(msg->flags & I2C_M_RD)
        {
            i2c_ops[op].command = I2C_MASTER_CMD_READ;
            i2c_ops[op].read.data = msg->buf;
            i2c_ops[op].read.total_bytes = msg->len;
            op++;
        }
        else
        {
            i2c_ops[op].command = I2C_MASTER_CMD_WRITE;
            i2c_ops[op].write.data = msg->buf;
            i2c_ops[op].write.total_bytes = msg->len;
            op++;
        }
        if(i == (data->nmsgs - 1))
        {
            i2c_ops[op++].command = I2C_MASTER_CMD_STOP;
        }
            i2c_master_execute_defined_operations(active_dev, i2c_ops, op, -1);
            //i2c transact data->msgs
    }
    return 0;
}

int os_devfs_i2c_ioctl(int fd, int cmd, va_list args)
{
    struct i2c_rdwr_ioctl_data *data;
    unsigned int *arg;
    switch(cmd)
    {
        case I2C_IOCTL_SET_SLAVE:
            arg = va_arg(args, unsigned int *);
            if(arg == NULL)
            {
                return -1;
            }
            fd_context[fd].iinfo.address = *arg;
            break;
        case I2C_IOCTL_RDWR:
            data = va_arg(args, struct i2c_rdwr_ioctl_data *);
            if(data == NULL)
            {
                return -1;
            }
            return os_devfs_i2c_rdwr(fd,data);
            break;
    }
    return 0;
}

int os_devfs_ioctl(void* ctx, int fd, int cmd, va_list args)
{
    if(fd < 0 || fd >= DEVFS_NUM_FD)
    {
        return -1;
    }
    if(fd_context[fd].inuse == 0)
    {
        return -1;
    }
    switch(fd_context[fd].type)
    {
        case HANDLE_IS_GPIO:
            return os_devfs_gpio_ioctl(fd, cmd, args);
            break;
        case HANDLE_IS_I2C:
            return os_devfs_i2c_ioctl(fd, cmd, args);
            break;
        case HANDLE_IS_WIFI:
            return os_wifi_ioctl(fd, cmd, args);
            break;
    }
    return -1;
}

static esp_err_t os_devfs_start_select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
        esp_vfs_select_sem_t select_sem, void **end_select_args)
{
    int i;
    FD_ZERO(&gpio_readfds_in);
    for(i=0;i<nfds;i++)
    {
        if(FD_ISSET(i,readfds))
        {
            if(fd_context[i].inuse == 0)
            {
                return ESP_ERR_INVALID_STATE;
            }
            else
            {
            }
        }
    }
    gpio_readfds_in = *readfds;
    gpio_readfds_out = readfds;
    FD_ZERO(readfds);
    gpio_select_sem = select_sem;
    *end_select_args = 0;
    return ESP_OK;
}

static esp_err_t os_devfs_end_select(void *end_select_args)
{
    FD_ZERO(&gpio_readfds_in);
    return ESP_OK;
}



static const esp_vfs_select_ops_t os_devfs_select = 
{
    .start_select = os_devfs_start_select,
    .end_select = os_devfs_end_select,
};

static const esp_vfs_dir_ops_t os_devfs_dir = 
{
    .opendir_p = os_devfs_opendir,
    .readdir_p = os_devfs_readdir,
    .closedir_p = os_devfs_closedir,
};

static const esp_vfs_fs_ops_t os_devfs = 
{
    .write_p = &os_devfs_write,
    .read_p = &os_devfs_read,
    .open_p = &os_devfs_open,
    .close_p = &os_devfs_close,
    .dir = &os_devfs_dir,
    //.opendir_p = &os_devfs_opendir,
    .ioctl_p = &os_devfs_ioctl,
    .select = &os_devfs_select,
};

void os_devfs_init(char *where)
{
    ESP_ERROR_CHECK(esp_vfs_register_fs(where, &os_devfs, ESP_VFS_FLAG_STATIC | ESP_VFS_FLAG_CONTEXT_PTR, NULL));
}
