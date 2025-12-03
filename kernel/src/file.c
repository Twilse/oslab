#include "klib.h"
#include "file.h"
#include "proc.h"
#include "vme.h"

#define TOTAL_FILE 128

file_t files[TOTAL_FILE];

#define TOTAL_PIPE 32

static pipe_t pipes[TOTAL_PIPE];

static pipe_t *pipe_alloc() {
    for (int i = 0; i < TOTAL_PIPE; i++) {
        if (pipes[i].read_open == 0 && pipes[i].write_open == 0) {
            return &pipes[i];
        }
    }
    return NULL;
}

void pipe_init(pipe_t *pipe) {
    pipe->read_pos = 0;
    pipe->write_pos = 0;
    pipe->read_open = 1;
    pipe->write_open = 1;
    pipe->empty = PIPE_SIZE;
    pipe->full = 0;
    // 互斥信号量初始为1
    // 条件变量信号量初始为0
    sem_init(&pipe->mutex, 1);
    sem_init(&pipe->cv_buf, 0);
    pipe->no = 0;
    memset(pipe->buffer, 0, PIPE_SIZE);
}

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

file_t *fopen(const char *path, int mode, int depth) {
    // 检查递归深度，防止软链接循环
    if (depth > 30 || depth < 0) {//todo should be 40
        return NULL;  // 递归深度超过限制
    }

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
  } else if(type == TYPE_SYMLINK){
      char target_path[MAX_NAME + 1];
      memset(target_path, 0, sizeof target_path);
      int read_len = iread(ip, 0, target_path, sizeof(target_path));
      if (read_len <= 0) {
          goto bad;  // 读取软链接内容失败
      }
      iclose(ip);

      // 递归打开目标文件
      file_t *target_fp = fopen(target_path, mode, depth + 1);
      if (target_fp) {
          fclose(fp);  // 释放临时分配的文件结构
          return target_fp;
      } else {
          goto bad;  // 目标文件打开失败
      }
  } else if(type == TYPE_FIFO){
      pipe_t *pipe = (pipe_t *)ififoaddr(ip);
      // 检查管道是否有效（持久性问题处理）
      if (pipe == NULL || pipe->no != ino(ip)) {
          // 需要重新分配管道
          pipe = pipe_alloc();
          if (pipe == NULL) {
              goto bad;
          }
          pipe_init(pipe);
          pipe->no = (int)ino(ip);
          isetfifo(ip, pipe);
      }
      fp->pipe = pipe;
      fp->type = TYPE_FIFO;
      fp->inode = ip;
      fp->offset = 0;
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
      case TYPE_PIPE:
      case TYPE_FIFO:
          return pipe_read(file, buf, size);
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
      case TYPE_PIPE:
      case TYPE_FIFO:
          return pipe_write(file, buf, size);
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
    if(file->type == TYPE_PIPE){
        // 处理管道关闭
        pipe_t *pipe = file->pipe;
        if (pipe) {
            // 进入临界区
            sem_p(&pipe->mutex);

            if (file->readable) {
                pipe->read_open = 0;
            } else if (file->writable) {
                pipe->write_open = 0;
            }

            // 如果读写端都关闭了，释放管道
            if (!pipe->read_open && !pipe->write_open) {
                pipe_close(pipe);
            }

            // 离开临界区并唤醒等待的进程
            sem_v(&pipe->mutex);
            sem_v(&pipe->cv_buf);
        }
    }
    if(file->type != TYPE_FILE && file->type != TYPE_FIFO) return;
    iclose(file->inode);
}

int flink(const char *oldpath, const char *newpath){
    inode_t *old_inode = iopen(oldpath, TYPE_NONE);
    if (old_inode == NULL) {
        return -1;
    }

    // 创建硬链接
    inode_t *new_inode = ilink(newpath, old_inode);
    if (new_inode == NULL) {
        iclose(old_inode);
        return -1;
    }

    // 关闭两个 inode
    iclose(new_inode);
    iclose(old_inode);

    return 0;
}

int fsymlink(const char *oldpath, const char *newpath){
    // 检查新路径是否已存在
    inode_t *test_inode = iopen(newpath, TYPE_NONE);
    if (test_inode != NULL) {
        iclose(test_inode);
        return -1;  // 新路径已存在
    }

    // 创建新文件作为软链接
    inode_t *new_file = iopen(newpath, TYPE_SYMLINK);
    if(new_file == NULL) return -1;

    // 准备写入的路径数据（确保以'\0'结尾）
    char path_data[MAX_NAME + 1];
    memset(path_data, 0, sizeof(path_data));
    strcpy(path_data, oldpath);

    // 将目标路径写入文件

    if(iwrite(new_file, 0, path_data, sizeof(path_data)) != sizeof (path_data)){
        panic("why\n");//todo
        iclose(new_file);
        return -1;
    }
    iclose(new_file);

    return 0;
}

int pipe_open(file_t *pipe_files[2]) {
    // TODO: WEEK11-link-pipe
    pipe_t *pipe = pipe_alloc();
    if(!pipe) return -1;

    // alloc read_side and write_side
    file_t *read_side = falloc();
    file_t *write_side = falloc();
    if (!read_side || !write_side) {
        if (read_side) fclose(read_side);
        if (write_side) fclose(write_side);
        return -1;
    }
    assert(read_side && write_side);

    // 设置文件结构
    read_side->type = TYPE_PIPE;
    read_side->pipe = pipe;
    read_side->inode = NULL;
    read_side->dev_op = NULL;
    read_side->readable = 1;
    read_side->writable = 0;
    read_side->offset = 0;
    read_side->ref = 1;

    write_side->type = TYPE_PIPE;
    write_side->pipe = pipe;
    write_side->inode = NULL;
    write_side->dev_op = NULL;
    write_side->readable = 0;
    write_side->writable = 1;
    write_side->offset = 0;
    write_side->ref = 1;

    // 初始化管道结构
    pipe_init(pipe);

    pipe_files[0] = read_side;
    pipe_files[1] = write_side;

    assert(pipe_files[0] && pipe_files[1]);

    return 0;
}

void pipe_close(pipe_t *pipe) {
    // TODO: WEEK11-link-pipe
    assert(pipe);
    pipe->read_open = 0;
    pipe->write_open = 0;
    memset(pipe->buffer, 0, PIPE_SIZE);
}

int pipe_write(file_t *file, const void *buf, uint32_t size) {
    pipe_t *pipe = file->pipe;
    if (!pipe->write_open) {
        return -1;  // 写端已关闭
    }

    const char *cbuf = buf;
    int written = 0;

    while (written < size) {
        // 等待条件：读端未关闭且缓冲区有空位
        while (pipe->read_open && pipe->empty == 0) {
            // 使用信号量模拟条件变量等待
            sem_p(&pipe->cv_buf);
        }

        if (!pipe->read_open) {
            // 读端已关闭，放弃剩余数据
            break;
        }

        // 进入临界区
        sem_p(&pipe->mutex);

        // 计算本次可写入的字节数
        int to_write = (int)size - written;
        if (to_write > pipe->empty) {
            to_write = pipe->empty;
        }

        // 写入数据（考虑环形缓冲区）
        for (int i = 0; i < to_write; i++) {
            pipe->buffer[pipe->write_pos] = cbuf[written + i];
            pipe->write_pos = (pipe->write_pos + 1) % PIPE_SIZE;
        }

        // 更新计数
        pipe->full += to_write;
        pipe->empty -= to_write;
        written += to_write;

        // 离开临界区
        sem_v(&pipe->mutex);

        // 通知等待的读者
        sem_v(&pipe->cv_buf);
    }

    return written;
}

int pipe_read(file_t *file, void *buf, uint32_t size) {
    pipe_t *pipe = file->pipe;
    if (!pipe->read_open) {
        return -1;  // 读端已关闭
    }

    char *cbuf = buf;
    int read = 0;

    // 等待条件：写端未关闭且缓冲区有数据
    while (pipe->write_open && pipe->full == 0) {
        // 使用信号量模拟条件变量等待
        sem_p(&pipe->cv_buf);
    }

    if (pipe->full == 0 && !pipe->write_open) {
        // 写端已关闭且没有数据可读
        return -1;
    }

    // 进入临界区
    sem_p(&pipe->mutex);

    // 计算本次可读取的字节数
    int to_read = (int)size - read;
    if (to_read > pipe->full) {
        to_read = pipe->full;
    }

    // 读取数据（考虑环形缓冲区）
    for (int i = 0; i < to_read; i++) {
        cbuf[read + i] = pipe->buffer[pipe->read_pos];
        pipe->read_pos = (pipe->read_pos + 1) % PIPE_SIZE;
    }

    // 更新计数
    pipe->full -= to_read;
    pipe->empty += to_read;
    read += to_read;

    // 离开临界区
    sem_v(&pipe->mutex);

    // 通知等待的写者
    sem_v(&pipe->cv_buf);

    return read;
}

file_t *mkfifo(const char *path, int mode){
    inode_t *test_inode = iopen(path, TYPE_NONE);
    if(test_inode != NULL) {
        iclose(test_inode);
        return NULL;
    }
    inode_t *inode = iopen(path, TYPE_FIFO);
    if(!inode) {
        return NULL;
    }

    pipe_t *new_pipe = pipe_alloc();
    if(!new_pipe){
        iclose(inode);
        return NULL;
    }
    pipe_init(new_pipe);

    file_t *fp = falloc();
    if(!fp){
        pipe_close(new_pipe);
        iclose(inode);
        return NULL;
    }

    isetfifo(inode, new_pipe);
    new_pipe->no = (int)ino(inode);

    fp->type = TYPE_FIFO;
    fp->pipe = new_pipe;
    fp->inode = inode;
    fp->readable = !(mode & O_WRONLY);
    fp->writable = (mode & O_WRONLY) || (mode & O_RDWR);
    fp->offset = 0;
    return fp;
}

void rmfifo(int no){
    // 遍历所有管道，找到对应 inode 号的管道并关闭
    if(no == 0) return;
    for (int i = 0; i < TOTAL_PIPE; i++) {
        if (pipes[i].no == no) {
            pipe_close(&pipes[i]);
            pipes[i].no = 0;  // 重置标记
            break;
        }
    }
}
