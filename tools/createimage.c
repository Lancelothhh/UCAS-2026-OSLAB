#include <assert.h>
#include <elf.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//[p1-task1~4]
//#define IMAGE_FILE "./image"

//[p1-task5]
#define KERNEL_IMAGE_FILE "./kernel_image"
#define APP_IMAGE_FILE "./app_image"
#define ARGS "[--extended] [--vm] <bootblock> <executable-file> ..."

#define SECTOR_SIZE 512
#define BOOT_LOADER_SIG_OFFSET 0x1fe
#define OS_SIZE_LOC (BOOT_LOADER_SIG_OFFSET - 2)
#define BOOT_LOADER_SIG_1 0x55
#define BOOT_LOADER_SIG_2 0xaa

#define NBYTES2SEC(nbytes) (((nbytes) / SECTOR_SIZE) + ((nbytes) % SECTOR_SIZE != 0))

/* TODO: [p1-task4] design your own task_info_t */
typedef struct {
    uint64_t app_location;
    uint64_t app_size;
    char name[32];
} task_info_t;

#define TASK_MAXNUM 16
static task_info_t taskinfo[TASK_MAXNUM];

/* structure to store command line options */
static struct {
    int vm;
    int extended;
} options;

/* prototypes of local functions */
static void create_image(int nfiles, char *files[]);
static void error(char *fmt, ...);
static void read_ehdr(Elf64_Ehdr *ehdr, FILE *fp);
static void read_phdr(Elf64_Phdr *phdr, FILE *fp, int ph, Elf64_Ehdr ehdr);
static uint64_t get_entrypoint(Elf64_Ehdr ehdr);
static uint32_t get_filesz(Elf64_Phdr phdr);
static uint32_t get_memsz(Elf64_Phdr phdr);
static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr);
static void write_padding(FILE *img, int *phyaddr, int new_phyaddr);
//[p1-task1~4]
// static void write_img_info(int nbytes_kernel, task_info_t *taskinfo,
//                            short tasknum, FILE *img);

//[p1-task5]                           
static void write_app_info(task_info_t *taskinfo,
                           short tasknum, FILE *img);
static void write_kernel_info(int nbytes_kernel, FILE *img);

int main(int argc, char **argv)
{
    char *progname = argv[0];

    /* process command line options */
    options.vm = 0;
    options.extended = 0;
    while ((argc > 1) && (argv[1][0] == '-') && (argv[1][1] == '-')) {
        char *option = &argv[1][2];

        if (strcmp(option, "vm") == 0) {
            options.vm = 1;
        } else if (strcmp(option, "extended") == 0) {
            options.extended = 1;
        } else {
            error("%s: invalid option\nusage: %s %s\n", progname,
                  progname, ARGS);
        }
        argc--;
        argv++;
    }
    if (options.vm == 1) {
        error("%s: option --vm not implemented\n", progname);
    }
    if (argc < 3) {
        /* at least 3 args (createimage bootblock main) */
        error("usage: %s %s\n", progname, ARGS);
    }
    create_image(argc - 1, argv + 1);
    return 0;
}

/* TODO: [p1-task4] assign your task_info_t somewhere in 'create_image' */
static void create_image(int nfiles, char *files[])
{
    int tasknum = nfiles - 2;
    int nbytes_kernel = 0;
    
    //[p1-task1~4]
    //int phyaddr = 0;
    //FILE *fp = NULL, *img = NULL;
    
    //[p1-task5]
    int kernel_phyaddr = 0;
    int app_phyaddr = 0;
    int not_first_app=0;
    FILE *fp = NULL, *kernel_img = NULL,*app_img=NULL;

    Elf64_Ehdr ehdr;
    Elf64_Phdr phdr;

    /* open the image file */

    //[p1-task1~4]
    // img = fopen(IMAGE_FILE, "w");
    // assert(img != NULL);

    //[p1-task5]
    kernel_img = fopen(KERNEL_IMAGE_FILE, "w");
    assert(kernel_img != NULL);
    app_img = fopen(APP_IMAGE_FILE, "w");
    assert(app_img != NULL);

    /* for each input file */
    for (int fidx = 0; fidx < nfiles; ++fidx) {

        int taskidx = fidx - 2;

        /* open input file */
        fp = fopen(*files, "r");
        assert(fp != NULL);

        /* read ELF header */
        read_ehdr(&ehdr, fp);
        printf("0x%04lx: %s\n", ehdr.e_entry, *files);

        //[p1-task1~4]
        // uint64_t phtaddr_before=app_phyaddr;

        //[p1-task5]
        uint64_t phtaddr_before=(not_first_app)?app_phyaddr:SECTOR_SIZE;

        /* for each program header */
        for (int ph = 0; ph < ehdr.e_phnum; ph++) {

            /* read program header */
            read_phdr(&phdr, fp, ph, ehdr);

            if (phdr.p_type != PT_LOAD) continue;

            /* write segment to the image */
            //[p1-task1~4]
            //write_segment(phdr, fp, img, &phyaddr);

            //[p1-task5]
            if (strcmp(*files, "bootblock") == 0 || strcmp(*files, "main") == 0) {
                write_segment(phdr, fp, kernel_img, &kernel_phyaddr);
            } else {
                if(not_first_app){
                    write_segment(phdr, fp, app_img, &app_phyaddr);
                }else{
                    not_first_app=1;
                    write_padding(app_img, &app_phyaddr, SECTOR_SIZE);
                    write_segment(phdr, fp, app_img, &app_phyaddr);
                }
            }

            /* update nbytes_kernel */
            if (strcmp(*files, "main") == 0) {
                nbytes_kernel += get_filesz(phdr);
            }
        }

        /* write padding bytes */
        /**
         * TODO:
         * 1. [p1-task3] do padding so that the kernel and every app program
         *  occupies the same number of sectors
         * 2. [p1-task4] only padding bootblock is allowed!
         */

         //[p1-task3]
        // if (strcmp(*files, "bootblock") == 0) {
        //     write_padding(img, &phyaddr, SECTOR_SIZE);
        // }
        // else if(strcmp(*files, "main") == 0){
        //     write_padding(img, &phyaddr, SECTOR_SIZE*(1+15));
        // }else{
        //     int target_sectors=16+(taskidx+1)*15;
        //     write_padding(img, &phyaddr, SECTOR_SIZE*target_sectors);
        // }

        //[p1-task4]
        // if (strcmp(*files, "bootblock") == 0) {
        //     write_padding(kernel_img, &phyaddr, SECTOR_SIZE);
        // }
        // uint64_t phtaddr_after=phyaddr;
        // if(fidx>=2){
        //         taskinfo[taskidx].app_location=phtaddr_before;
        //         taskinfo[taskidx].app_size=phtaddr_after-phtaddr_before;
        //         strcpy(taskinfo[taskidx].name,*files);
        //     }

        //[p1-task5]
        if (strcmp(*files, "bootblock") == 0) {
            write_padding(kernel_img, &kernel_phyaddr, SECTOR_SIZE);
        }
        uint64_t phtaddr_after=app_phyaddr;
        if(fidx>=2){
                taskinfo[taskidx].app_location=phtaddr_before;
                taskinfo[taskidx].app_size=phtaddr_after-phtaddr_before;
                strcpy(taskinfo[taskidx].name,*files);
            }

        fclose(fp);
        files++;
    }
    //[p1-task1~4]
    //write_img_info(nbytes_kernel, taskinfo, tasknum, img);
    //fclose(img);

    //[p1-task5]
    write_kernel_info(nbytes_kernel, kernel_img);
    write_app_info(taskinfo, tasknum,app_img);
    fclose(kernel_img);
    fclose(app_img);
}

static void read_ehdr(Elf64_Ehdr * ehdr, FILE * fp)
{
    int ret;

    ret = fread(ehdr, sizeof(*ehdr), 1, fp);
    assert(ret == 1);
    assert(ehdr->e_ident[EI_MAG1] == 'E');
    assert(ehdr->e_ident[EI_MAG2] == 'L');
    assert(ehdr->e_ident[EI_MAG3] == 'F');
}

static void read_phdr(Elf64_Phdr * phdr, FILE * fp, int ph,
                      Elf64_Ehdr ehdr)
{
    int ret;

    fseek(fp, ehdr.e_phoff + ph * ehdr.e_phentsize, SEEK_SET);
    ret = fread(phdr, sizeof(*phdr), 1, fp);
    assert(ret == 1);
    if (options.extended == 1) {
        printf("\tsegment %d\n", ph);
        printf("\t\toffset 0x%04lx", phdr->p_offset);
        printf("\t\tvaddr 0x%04lx\n", phdr->p_vaddr);
        printf("\t\tfilesz 0x%04lx", phdr->p_filesz);
        printf("\t\tmemsz 0x%04lx\n", phdr->p_memsz);
    }
}

static uint64_t get_entrypoint(Elf64_Ehdr ehdr)
{
    return ehdr.e_entry;
}

static uint32_t get_filesz(Elf64_Phdr phdr)
{
    return phdr.p_filesz;
}

static uint32_t get_memsz(Elf64_Phdr phdr)
{
    return phdr.p_memsz;
}

static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr)
{
    if (phdr.p_memsz != 0 && phdr.p_type == PT_LOAD) {
        /* write the segment itself */
        /* NOTE: expansion of .bss should be done by kernel or runtime env! */
        if (options.extended == 1) {
            printf("\t\twriting 0x%04lx bytes\n", phdr.p_filesz);
        }
        fseek(fp, phdr.p_offset, SEEK_SET);
        while (phdr.p_filesz-- > 0) {
            fputc(fgetc(fp), img);
            (*phyaddr)++;
        }
    }
}

static void write_padding(FILE *img, int *phyaddr, int new_phyaddr)
{
    if (options.extended == 1 && *phyaddr < new_phyaddr) {
        printf("\t\twrite 0x%04x bytes for padding\n", new_phyaddr - *phyaddr);
    }

    while (*phyaddr < new_phyaddr) {
        fputc(0, img);
        (*phyaddr)++;
    }
}

// static void write_img_info(int nbytes_kernel, task_info_t *taskinfo,
//                            short tasknum, FILE * img)
// {
//     // TODO: [p1-task3] & [p1-task4] write image info to some certain places
//     // NOTE: os size, infomation about app-info sector(s) ...

//     //[p1-task3]
//     // int sector_count=NBYTES2SEC(nbytes_kernel);
//     // fseek(img,OS_SIZE_LOC,SEEK_SET);
//     // fwrite(&sector_count,sizeof(short),1,img);
//     // fseek(img,OS_SIZE_LOC-2,SEEK_SET);
//     // fwrite(&tasknum,sizeof(short),1,img);

//     //[p1-task4]
//     fseek(img,0,SEEK_END);
//     long current_offset=ftell(img);

//     long padding =(SECTOR_SIZE-current_offset%SECTOR_SIZE)%SECTOR_SIZE;
//     for (long i=0;i<padding;++i) {
//         fputc(0,img);
//     }

//     long taskinfo_offset=ftell(img);
//     unsigned short taskinfo_sector=taskinfo_offset/SECTOR_SIZE;
//     fwrite(taskinfo,sizeof(task_info_t),tasknum,img);
//     fseek(img,OS_SIZE_LOC-4,SEEK_SET);
//     fwrite(&taskinfo_sector,sizeof(unsigned short),1,img);

//     unsigned short kernel_size=(unsigned short)nbytes_kernel;
//     fseek(img,OS_SIZE_LOC,SEEK_SET);
//     fwrite(&kernel_size,sizeof(unsigned short),1,img);

//     fseek(img,OS_SIZE_LOC-2,SEEK_SET);
//     fwrite(&tasknum,sizeof(short),1,img);

// }

static void write_kernel_info(int nbytes_kernel, FILE *img)
{
    unsigned short kernel_size=(unsigned short)nbytes_kernel;
    unsigned short app_image_start_sector=NBYTES2SEC(nbytes_kernel)+1;

    fseek(img,OS_SIZE_LOC-2,SEEK_SET);
    fwrite(&app_image_start_sector,sizeof(unsigned short),1,img);
    fseek(img,OS_SIZE_LOC,SEEK_SET);
    fwrite(&kernel_size,sizeof(unsigned short),1,img);

}

static void write_app_info(task_info_t *taskinfo,
                           short tasknum, FILE *img)
{
    fseek(img,0,SEEK_END);
    long current_offset=ftell(img);

    long padding =(SECTOR_SIZE-current_offset%SECTOR_SIZE)%SECTOR_SIZE;

    for (long i=0;i<padding;++i) {
        fputc(0,img);
    }

    long taskinfo_offset=ftell(img);
    unsigned short taskinfo_sector=taskinfo_offset/SECTOR_SIZE;
    fwrite(taskinfo,sizeof(task_info_t),tasknum,img);
    fseek(img,0,SEEK_SET);
    fwrite(&taskinfo_sector,sizeof(unsigned short),1,img);
    fseek(img,2,SEEK_SET);
    fwrite(&tasknum,sizeof(short),1,img);
}

/* print an error message and exit */
static void error(char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    if (errno != 0) {
        perror(NULL);
    }
    exit(EXIT_FAILURE);
}
