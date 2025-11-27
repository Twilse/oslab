#include "klib.h"
#include "file.h"
#include "proc.h"
#include "vme.h"

#define TOTAL_FILE 128

file_t files[TOTAL_FILE];

static file_t *falloc() {
  // Lab3-1: find a file whose ref==0, init it, inc ref and return it, return NULL if none
//  TODO();
    for(int i = 0; i < TOTAL_FILE; i++){
        file_t *curr_file = &files[i];
        if(curr_file->ref == 0){
            curr_file->type = TYPE_NONE;
            curr_file->ref++;
            return curr_file;
        }
    }
    return NULL;
}

file_t *fopen(const char *path, int mode) {
  file_t *fp = falloc();
  inode_t *ip = NULL;
  if (!fp) goto bad;
  // TODO: Lab3-2, determine type according to mode
  // iopen in Lab3-2: if file exist, open and return it
  //       if file not exist and type==TYPE_NONE, return NULL
  //       if file not exist and type!=TYPE_NONE, create the file as type
  // you can ignore this in Lab3-1
  int open_type = 114514;
  if(!(mode & O_CREATE)){
      open_type = TYPE_NONE;
  }else if(mode & O_DIR){//有O_DIR位
      open_type = TYPE_DIR;
  }else{//没有O_DIR位
      open_type = TYPE_FILE;
  }
  ip = iopen(path, open_type);
  if (!ip) goto bad;
  int type = itype(ip);
  if (type == TYPE_FILE || type == TYPE_DIR) {
    // TODO: Lab3-2, if type is not DIR, go bad if mode&O_DIR
    if((mode & O_DIR) && type != TYPE_DIR) goto bad;

    // TODO: Lab3-2, if type is DIR, go bad if mode WRITE or TRUNC
    //如果打开的是目录，但mode中有O_WRONLY、O_RDWR或O_TRUNC（即要写或清空），也应跳转到bad关闭文件并返回NULL。
    if(type == TYPE_DIR && (mode & (O_WRONLY | O_RDWR | O_TRUNC))) goto bad;

    // TODO: Lab3-2, if mode&O_TRUNC, trunc the file
    if(type == TYPE_FILE && mode & O_TRUNC){
        itrunc(ip);
    }

    fp->type = TYPE_FILE; // file_t don't and needn't distingush between file and dir
    fp->inode = ip;
    fp->offset = 0;
  } else if (type == TYPE_DEV) {
    fp->type = TYPE_DEV;
    fp->dev_op = dev_get(idevid(ip));
    iclose(ip);
    ip = NULL;
  } else assert(0);
  fp->readable = !(mode & O_WRONLY);
  fp->writable = (mode & O_WRONLY) || (mode & O_RDWR);
  return fp;
bad:
  if (fp) fclose(fp);
  if (ip) iclose(ip);
  return NULL;
}

int fread(file_t *file, void *buf, uint32_t size) {
  // Lab3-1, distribute read operation by file's type
  // remember to add offset if type is FILE (check if iread return value >= 0!)
  if (!file->readable) return -1;
//  TODO();
  PD *curr_pd = proc_curr()->pgdir;
  uint32_t start = PAGE_DOWN(buf);
  uint32_t end = PAGE_UP(buf + size);
  for(uint32_t va = start; va < end; va += PGSIZE){
      PTE *pte = vm_walkpte(curr_pd, va, 0);
      if(pte == NULL || pte->present == 0){//无效的pte或者pte不存在
          vm_pgfault(va, 0);
      }else if(pte->read_write == 0){
          vm_pgfault(va, 0x2);
      }
  }
  switch (file->type) {
      case TYPE_FILE:{
          int len = iread(file->inode, file->offset, buf, size);
          if(len < 0) return -1;
          file->offset += len;
          return len;
      }
      case TYPE_DEV:
          return file->dev_op->read(buf, size);
      default:
          panic("error type\n");
    }
}

int fwrite(file_t *file, const void *buf, uint32_t size) {
  // Lab3-1, distribute write operation by file's type
  // remember to add offset if type is FILE (check if iwrite return value >= 0!)
  if (!file->writable) return -1;
//  TODO();
  inode_t *inode = file->inode;

  switch (file->type) {
      case TYPE_FILE:{
          int len = iwrite(inode, file->offset, buf, size);
          if(len < 0) return -1;
          file->offset += len;
          return len;
      }
      case TYPE_DEV:
          return file->dev_op->write(buf, size);
      default:
          panic("error type\n");
    }
}

uint32_t fseek(file_t *file, uint32_t off, int whence) {//尽管文档说为了简化选择不支持off>文件大小，但目前是支持的
  // Lab3-1, change file's offset, do not let it cross file's size
  if (file->type == TYPE_FILE) {
//    TODO();
      switch (whence) {
          case SEEK_SET:
              file->offset = off;
              break;
          case SEEK_CUR:
              file->offset += off;
              break;
          case SEEK_END:
              file->offset = isize(file->inode) + off;
              break;
          default:
              return (uint32_t)-1;
      }
      return file->offset;
  }
  return -1;
}

file_t *fdup(file_t *file) {
  // Lab3-1, inc file's ref, then return itself
//  TODO();
    file->ref++;
    return file;
}

void fclose(file_t *file) {
  // Lab3-1, dec file's ref, if ref==0 and it's a file, call iclose
//  TODO();
    file->ref--;
    if(file->ref > 0) return;
    if(file->type != TYPE_FILE) return;
    iclose(file->inode);
}
