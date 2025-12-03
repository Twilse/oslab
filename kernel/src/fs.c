#include "klib.h"
#include "fs.h"
#include "disk.h"
#include "proc.h"

#ifdef EASY_FS

#define MAX_FILE  (SECTSIZE / sizeof(dinode_t))
#define MAX_DEV   16
#define MAX_INODE (MAX_FILE + MAX_DEV)

// On disk inode
typedef struct dinode {
  uint32_t start_sect;
  uint32_t length;
  char name[MAX_NAME + 1];
} dinode_t;

// On OS inode, dinode with special info
struct inode {
  int valid;
  int type;
  int dev; // dev_id if type==TYPE_DEV
  dinode_t dinode;
};

static inode_t inodes[MAX_INODE];

void init_fs() {
  dinode_t buf[MAX_FILE];
  read_disk(buf, 256);
  for (int i = 0; i < MAX_FILE; ++i) {
    inodes[i].valid = 1;
    inodes[i].type = TYPE_FILE;
    inodes[i].dinode = buf[i];
  }
}

inode_t *iopen(const char *path, int type) {
  for (int i = 0; i < MAX_INODE; ++i) {
    if (!inodes[i].valid) continue;
    if (strcmp(path, inodes[i].dinode.name) == 0) {
      return &inodes[i];
    }
  }
  return NULL;
}

int iread(inode_t *inode, uint32_t off, void *buf, uint32_t len) {
  assert(inode);
  char *cbuf = buf;
  char dbuf[SECTSIZE];
  uint32_t curr = -1;
  uint32_t total_len = inode->dinode.length;
  uint32_t st_sect = inode->dinode.start_sect;
  int i;
  for (i = 0; i < len && off < total_len; ++i, ++off) {
    if (curr != off / SECTSIZE) {
      read_disk(dbuf, st_sect + off / SECTSIZE);
      curr = off / SECTSIZE;
    }
    *cbuf++ = dbuf[off % SECTSIZE];
  }
  return i;
}

void iadddev(const char *name, int id) {
  assert(id < MAX_DEV);
  inode_t *inode = &inodes[MAX_FILE + id];
  inode->valid = 1;
  inode->type = TYPE_DEV;
  inode->dev = id;
  strcpy(inode->dinode.name, name);
}

uint32_t isize(inode_t *inode) {
  return inode->dinode.length;
}

int itype(inode_t *inode) {
  return inode->type;
}

uint32_t ino(inode_t *inode) {
  return inode - inodes;
}

int idevid(inode_t *inode) {
  return inode->type == TYPE_DEV ? inode->dev : -1;
}

int iwrite(inode_t *inode, uint32_t off, const void *buf, uint32_t len) {
  panic("write doesn't support");
}

void itrunc(inode_t *inode) {
  panic("trunc doesn't support");
}

inode_t *idup(inode_t *inode) {
  return inode;
}

void iclose(inode_t *inode) { /* do nothing */ }

int iremove(const char *path) {
  panic("remove doesn't support");
}

#else

#define DISK_SIZE (128 * 1024 * 1024)
#define BLK_NUM   (DISK_SIZE / BLK_SIZE)

#define NDIRECT   12
#define NINDIRECT (BLK_SIZE / sizeof(uint32_t))

#define IPERBLK   (BLK_SIZE / sizeof(dinode_t)) // inode num per blk

// super block
typedef struct super_block {
  uint32_t bitmap; // block num of bitmap
  uint32_t istart; // start block no of inode blocks
  uint32_t inum;   // total inode num
  uint32_t root;   // inode no of root dir
} sb_t;

// On disk inode
//typedef struct dinode {
//  uint32_t type;   // file type
//  uint32_t device; // if it is a dev, its dev_id
//  uint32_t size;   // file size
//  uint32_t addrs[NDIRECT + 1]; // data block addresses, 12 direct and 1 indirect
//} dinode_t;
//
//struct inode {
//  int no;
//  int ref;
//  int del;
//  dinode_t dinode;
//};

//week10
// On disk inode
typedef struct dinode {
  uint16_t type;   // file type
  uint16_t link_count; // link count for hard link
  union {
      uint32_t device;   // dev_id for device files
      uint32_t pipe;     // pipe addr for FIFO files
  };
  uint32_t size;   // file size
  uint32_t addrs[NDIRECT + 1]; // data block addresses, 12 direct and 1 first indirect
} dinode_t;

#define DINODE_NUM 128
typedef struct dinode_no {
  dinode_t dinode;
  uint32_t no;
} dinode_no_t;

static dinode_no_t open_dinodes[DINODE_NUM];//这个数组记录了系统内部当前的活动dinode表信息。

struct inode {
  int no;
  int ref;
  int del;
  dinode_t *dinode;
};

#define SUPER_BLOCK 32
static sb_t sb;

void init_fs() {
  bread(&sb, sizeof(sb), SUPER_BLOCK, 0);
}

#define I2BLKNO(no)  (sb.istart + no / IPERBLK)
#define I2BLKOFF(no) ((no % IPERBLK) * sizeof(dinode_t))

static void diread(dinode_t *di, uint32_t no) {
  bread(di, sizeof(dinode_t), I2BLKNO(no), I2BLKOFF(no));
}

static void diwrite(const dinode_t *di, uint32_t no) {
  bwrite(di, sizeof(dinode_t), I2BLKNO(no), I2BLKOFF(no));
}

static uint32_t dialloc(int type) {
  // Lab3-2: iterate all dinode, find a empty one (type==TYPE_NONE)
  // set type, clean other infos and return its no (remember to write back)
  // if no empty one, just abort
  // note that first (0th) inode always unused, because dirent's inode 0 mark invalid
  dinode_t dinode;
  for (uint32_t i = 1; i < sb.inum; ++i) {
    diread(&dinode, i);
//    TODO();
    if(dinode.type != TYPE_NONE) continue;
    dinode.type = type;
    dinode.link_count = 1;
    diwrite(&dinode, i);
    return i;
  }
  assert(0);
}

static void difree(uint32_t no) {
  dinode_t dinode;
  memset(&dinode, 0, sizeof dinode);
  diwrite(&dinode, no);
}

static uint32_t balloc() {
  // Lab3-2: iterate bitmap, find one free block
  // set the bit, clean the blk (can call bzero) and return its no
  // if no free block, just abort
  uint32_t byte;
  for (int i = 0; i < BLK_NUM / 32; ++i) {
    bread(&byte, 4, sb.bitmap, i * 4);
    if (byte != 0xffffffff) {
//      TODO();
        for(int j = 0; j < 32; j++){
            if((0x1 << j) & (~byte)){
                uint32_t no = (32 * i) + j;
                bzero(no);
                byte |= (0x1 << j);
                bwrite(&byte, 4, sb.bitmap, i * 4);
                return no;
            }
        }
    }
  }
  assert(0);
}

static void bfree(uint32_t blkno) {
  // Lab3-2: clean the bit of blkno in bitmap
  assert(blkno >= 64); // cannot free first 64 block
//  TODO();
  uint32_t byte;
  bread(&byte, 4, sb.bitmap, (blkno / 32) * 4);
  byte &= ~(0x1 << (blkno % 32));
  bwrite(&byte, 4, sb.bitmap, (blkno / 32) * 4);

}

#define INODE_NUM 128
static inode_t inodes[INODE_NUM];

static inode_t *iget(uint32_t no) {
  // Lab3-2
  // if there exist one inode whose no is just no, inc its ref and return it
  // otherwise, find a empty inode slot, init it and return it
  // if no empty inode slot, just abort
//  TODO();
  for(int i = 0; i < INODE_NUM; i++){
    inode_t *inode = &inodes[i];
    if(inode->no == no && inode->ref > 0){
      inode->ref++;
        assert(inode->dinode != NULL);
      return inode;
    }
  }

  inode_t *inode = NULL;
  for(int i = 0; i < INODE_NUM; i++){
    if(inodes[i].ref == 0){
      inode = &inodes[i];
      inode->no = (int)no;
      inode->ref = 1;
      inode->del = 0;

      bool flag = false;
      for(int j = 0; j < DINODE_NUM; j++){
        if(open_dinodes[j].no == no){
          inode->dinode = &open_dinodes[j].dinode;
          flag = true;
          break;
        }
      }
      if(flag) break;

      for(int j = 0; j < DINODE_NUM; j++){
        if(open_dinodes[j].no == 0){
          open_dinodes[j].no = no;
          inode->dinode = &open_dinodes[j].dinode;
          break;
        }
      }
      assert(inode != NULL && inode->dinode != NULL);
      break;
    }
  }
  assert(inode != NULL && inode->dinode != NULL);
  diread(inode->dinode, no);
  return inode;
}

static void iupdate(inode_t *inode) {
  // Lab3-2: sync the inode->dinode to disk
  // call me EVERYTIME after you edit inode->dinode
  diwrite(inode->dinode, inode->no);
}


// Copy the next path element from path into name.
// Return a pointer to the element following the copied one.
// The returned path has no leading slashes,
// so the caller can check *path=='\0' to see if the name is the last one.
// If no name to remove, return NULL.
//
// Examples:
//   skipelem("a/bb/c", name) = "bb/c", setting name = "a"
//   skipelem("///a//bb", name) = "bb", setting name = "a"
//   skipelem("a", name) = "", setting name = "a"
//   skipelem("", name) = skipelem("////", name) = NULL
//
static const char* skipelem(const char *path, char *name) {
  assert(path != NULL && name != NULL);
  const char *s;
  int len;
  while (*path == '/') path++;
  if (*path == 0) return 0;
  s = path;
  while(*path != '/' && *path != 0) path++;
  len = path - s;
  if (len >= MAX_NAME) {
    memcpy(name, s, MAX_NAME);
    name[MAX_NAME] = 0;
  } else {
    memcpy(name, s, len);
    name[len] = 0;
  }
  while (*path == '/') path++;
  return path;
}

static void idirinit(inode_t *inode, inode_t *parent) {
  // Lab3-2: init the dir inode, i.e. create . and .. dirent
  assert(inode->dinode->type == TYPE_DIR);
  assert(parent->dinode->type == TYPE_DIR); // both should be dir
  assert(inode->dinode->size == 0); // inode shoule be empty
  dirent_t dirent;
  // set .
  dirent.inode = inode->no;
  strcpy(dirent.name, ".");
  iwrite(inode, 0, &dirent, sizeof dirent);
  // set ..
  dirent.inode = parent->no;
  strcpy(dirent.name, "..");
  iwrite(inode, sizeof dirent, &dirent, sizeof dirent);
}

static inode_t *ilookup(inode_t *parent, const char *name, uint32_t *off, int type) {
  // Lab3-2: iterate the parent dir, find a file whose name is name
  // if off is not NULL, store the offset of the dirent_t to it
  // if no such file and type == TYPE_NONE, return NULL
  // if no such file and type != TYPE_NONE, create the file with the type
  assert(parent->dinode->type == TYPE_DIR); // parent must be a dir
  dirent_t dirent;
  uint32_t size = parent->dinode->size, empty = size;
  for (uint32_t i = 0; i < size; i += sizeof dirent) {
    // directory is a file containing a sequence of dirent structures
    iread(parent, i, &dirent, sizeof dirent);
    if (dirent.inode == 0) {
      // an invalid dirent, record the offset (used in create file), then skip
      if (empty == size) empty = i;
      continue;
    }
    // a valid dirent, compare the name
//    TODO();
    if(strcmp(dirent.name, name) != 0) continue;
    if(off != NULL){
      *off = i;
    }
    return iget(dirent.inode);
  }
  // not found
  if (type == TYPE_NONE) return NULL;
  // need to create the file, first alloc inode, then init dirent, write it to parent
  // if you create a dir, remember to init it's . and ..
//  TODO();
  uint32_t inode_no = dialloc(type);
  inode_t *inode = iget(inode_no);
  if(type == TYPE_DIR) idirinit(inode, parent);
  dirent_t new_dirent;
  new_dirent.inode = inode_no;
  strcpy(new_dirent.name, name);
  iwrite(parent, empty, &new_dirent, sizeof new_dirent);
  if(off != NULL) *off = empty;
  return inode;
}

static inode_t *iopen_parent(const char *path, char *name) {
  // Lab3-2: open the parent dir of path, store the basename to name
  // if no such parent, return NULL
  inode_t *ip, *next;
  // set search starting inode
  if (path[0] == '/') {
    ip = iget(sb.root);
  } else {
    ip = idup(proc_curr()->group_leader->cwd);
  }
  assert(ip);
  while ((path = skipelem(path, name))) {
    // curr round: need to search name in ip
    if (ip->dinode->type != TYPE_DIR) {
      // not dir, cannot search
      iclose(ip);
      return NULL;
    }
    if (*path == 0) {
      // last search, return ip because we just need parent
      return ip;
    }
    // not last search, need to continue to find parent
    next = ilookup(ip, name, NULL, 0);
    if (next == NULL) {
      // name not exist
      iclose(ip);
      return NULL;
    }
    iclose(ip);
    ip = next;
  }
  iclose(ip);
  return NULL;
}

inode_t *iopen(const char *path, int type) {
  // Lab3-2: if file exist, open and return it
  // if file not exist and type==TYPE_NONE, return NULL
  // if file not exist and type!=TYPE_NONE, create the file as type
  char name[MAX_NAME + 1];
  if (skipelem(path, name) == NULL) {
    // no parent dir for path, path is "" or "/"
    // "" is an invalid path, "/" is root dir
    return path[0] == '/' ? iget(sb.root) : NULL;
  }
  // path do have parent, use iopen_parent and ilookup to open it
  // remember to close the parent inode after you ilookup it
//  TODO();
  inode_t *parent = iopen_parent(path, name);
  if(parent == NULL) return NULL;
  inode_t *file = ilookup(parent, name, NULL, type);
  iclose(parent);
  return file;
}

static uint32_t iwalk(inode_t *inode, uint32_t no) {
  // return the blkno of the file's data's no th block, if no, alloc it
  if (no < NDIRECT) {
    // direct address
//    TODO();
    uint32_t *res = &inode->dinode->addrs[no];
    if(*res == 0){
      *res = balloc();
      iupdate(inode);
    }
    return *res;
  }
  no -= NDIRECT;
  if (no < NINDIRECT) {
    // indirect address
//    TODO();
    uint32_t *indirect_idx_block_no = &inode->dinode->addrs[NDIRECT];
    if(*indirect_idx_block_no == 0){
      *indirect_idx_block_no = balloc();
      iupdate(inode);
    }
    uint32_t block_no;
    bread(&block_no, sizeof block_no, *indirect_idx_block_no, (no * (sizeof block_no)));
    if(block_no == 0){
      block_no = balloc();
      bwrite(&block_no, sizeof block_no, *indirect_idx_block_no, (no * (sizeof block_no)));
    }
    return block_no;
  }
  assert(0); // file too big, not need to handle this case
}

int iread(inode_t *inode, uint32_t off, void *buf, uint32_t len) {
  // Lab3-2: read the inode's data [off, MIN(off+len, size)) to buf
  // use iwalk to get the blkno and read blk by blk
//  TODO();
    int off_in_mem = 0;
    uint32_t end = (off + len) < inode->dinode->size ? (off + len) : inode->dinode->size;
    for(uint32_t no = off / BLK_SIZE; no < (end % BLK_SIZE == 0 ? (end / BLK_SIZE) : (end / BLK_SIZE) + 1); no++){
        uint32_t blk_no = iwalk(inode, no);
        uint32_t read_start = no * BLK_SIZE < off ? off : no * BLK_SIZE;
        uint32_t read_end = (no + 1) * BLK_SIZE < end ? (no + 1) * BLK_SIZE : end;
        uint32_t read_len = read_end - read_start;
        assert(read_len <= BLK_SIZE);
        bread((uint8_t *)buf + off_in_mem, read_len, blk_no, read_start % BLK_SIZE);
        off_in_mem += (int)read_len;
    }
    return off_in_mem;
}

int iwrite(inode_t *inode, uint32_t off, const void *buf, uint32_t len) {
  // Lab3-2: write buf to the inode's data [off, off+len)
  // if off>size, return -1 (can not cross size before write)
  // if off+len>size, update it as new size (but can cross size after write)
  // use iwalk to get the blkno and read blk by blk
//  TODO();
    if(off > isize(inode)) return -1;
    int off_in_mem = 0;
    uint32_t end = off + len;
    for(uint32_t no = off / BLK_SIZE; no < (end % BLK_SIZE == 0 ? (end / BLK_SIZE) : (end / BLK_SIZE) + 1); no++){
        uint32_t blk_no = iwalk(inode, no);
        uint32_t read_start = no * BLK_SIZE < off ? off : no * BLK_SIZE;
        uint32_t read_end = (no + 1) * BLK_SIZE < end ? (no + 1) * BLK_SIZE : end;
        uint32_t read_len = read_end - read_start;
        assert(read_len <= BLK_SIZE);
        bwrite((uint8_t *)buf + off_in_mem, read_len, blk_no, read_start % BLK_SIZE);
        off_in_mem += (int)read_len;
    }
    if(end > inode->dinode->size){
        inode->dinode->size = end;
        iupdate(inode);
    }
    return off_in_mem;
}

void itrunc(inode_t *inode) {
  // Lab3-2: free all data block used by inode (direct and indirect)
  // mark all address of inode 0 and mark its size 0
//  TODO();
    // 释放直接索引块
    for (int i = 0; i < NDIRECT; i++) {
        if (inode->dinode->addrs[i] != 0) {
            bfree(inode->dinode->addrs[i]);
            inode->dinode->addrs[i] = 0;
        }
    }

    // 释放间接索引块
    if (inode->dinode->addrs[NDIRECT] != 0) {
        uint32_t indirect_block[BLK_SIZE / 4];
        bread(indirect_block, BLK_SIZE, inode->dinode->addrs[NDIRECT], 0);

        for (int i = 0; i < BLK_SIZE / 4; i++) {
            if (indirect_block[i] != 0) {
                bfree(indirect_block[i]);
            }
        }

        bfree(inode->dinode->addrs[NDIRECT]);
        inode->dinode->addrs[NDIRECT] = 0;
    }

    inode->dinode->size = 0;
    iupdate(inode);
}

inode_t *idup(inode_t *inode) {
  assert(inode);
  inode->ref += 1;
  return inode;
}

void iclose(inode_t *inode) {
  assert(inode);
  if (inode->ref == 1 && inode->del) {
    //fifo file
    if(inode->dinode->type == TYPE_FIFO){
        rmfifo(inode->no);
    }
    itrunc(inode);
    difree(inode->no);
    for(int i = 0; i < DINODE_NUM; i++){ // 在活动dinode数组中找到对应的项并释放它
        if(&(open_dinodes[i].dinode) == inode->dinode){
            open_dinodes[i].no = 0;
            inode->dinode = NULL;
            break;
        }
    }
  }
  inode->ref -= 1;
}

uint32_t isize(inode_t *inode) {
//  assert(inode);
//  assert(inode->dinode != NULL);
  return inode->dinode->size;
}

int itype(inode_t *inode) {
//  assert(inode);
//  assert(inode->dinode != NULL);
  return inode->dinode->type;
}

uint32_t ino(inode_t *inode) {
  return inode->no;
}

int idevid(inode_t *inode) {
  assert(inode);
  assert(inode->dinode != NULL);
  return (int)(itype(inode) == TYPE_DEV ? inode->dinode->device : -1);
}

void iadddev(const char *name, int id) {
  inode_t *ip = iopen(name, TYPE_DEV);
  assert(ip);
  ip->dinode->device = id;
  iupdate(ip);
  iclose(ip);
}

static int idirempty(inode_t *inode) {
  // Lab3-2: return whether the dir of inode is empty
  // the first two dirent of dir must be . and ..
  // you just need to check whether other dirent are all invalid
  assert(inode->dinode->type == TYPE_DIR);
//  TODO();
  dirent_t dirent;
    for(int off = 2 * sizeof dirent; off < isize(inode); off += sizeof dirent){
      if(iread(inode, off, &dirent, sizeof dirent) != sizeof dirent) continue;
      if(dirent.inode != 0) return 0;
  }
  return 1;
}

int iremove(const char *path) {
  // Lab3-2: remove the file, return 0 on success, otherwise -1
  // first open its parent, if no parent, return -1
  // then find file in parent, if not exist, return -1
  // if the file need to remove is a dir, only remove it when it's empty
  // . and .. cannot be remove, so check name set by iopen_parent
  // remove a file just need to clean the empty_dirent points to it and set its inode's del
  // the real remove will be done at iclose, after everyone close it
//  TODO();
    char name[MAX_NAME + 1];
    inode_t *dir = iopen_parent(path, name);
    if(dir == NULL) return -1;
    if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        iclose(dir);
        return -1;
    }

    uint32_t off;
    inode_t *file = ilookup(dir, name, &off, TYPE_NONE);

    if(file == NULL){
        iclose(dir);
        return -1;
    }

    // 检查是否是非空目录
    if(itype(file) == TYPE_DIR && !idirempty(file)){
        iclose(file);
        iclose(dir);
        return -1;
    }

    file->dinode->link_count--;
    iupdate(file);

    if(file->dinode->link_count == 0) {
        file->del = 1;
    }

    dirent_t empty_dirent;
    memset(&empty_dirent, 0, sizeof empty_dirent);
    iwrite(dir, off, &empty_dirent, sizeof empty_dirent);
    iclose(file);
    iclose(dir);
    return 0;

}

inode_t *ilink(const char *path, inode_t *old_inode){
    if (old_inode == NULL) return NULL;

    char name[MAX_NAME + 1];
    inode_t *parent = iopen_parent(path, name);
    if (parent == NULL) return NULL;

    // 检查父目录类型
    if (parent->dinode->type != TYPE_DIR) {
        iclose(parent);
        return NULL;
    }

    // 遍历父目录，检查文件名是否已存在
    dirent_t dirent;
    uint32_t size = parent->dinode->size;
    uint32_t empty_offset = size;

    for (uint32_t i = 0; i < size; i += sizeof(dirent)) {
        iread(parent, i, &dirent, sizeof(dirent));
        if (dirent.inode == 0) {
            if (empty_offset == size) empty_offset = i;
            continue;
        }
        if (strcmp(dirent.name, name) == 0) {
            // 文件名已存在
            iclose(parent);
            return NULL;
        }
    }

    // 创建新的目录项指向现有的 dinode
    dirent.inode = old_inode->no;
    strcpy(dirent.name, name);

    // 如果目录空间不足，扩展目录
//    if (empty_offset + sizeof(dirent) > size) {
//        parent->dinode->size = empty_offset + sizeof(dirent);
//        iupdate(parent);
//    }

    iwrite(parent, empty_offset, &dirent, sizeof(dirent));

    // 增加原 new_inode 的链接计数
    old_inode->dinode->link_count++;
    iupdate(old_inode);

    // 创建新的 new_inode 结构指向相同的 dinode
    inode_t *new_inode = NULL;
    uint32_t no = old_inode->no;
    for(int i = 0; i < INODE_NUM; i++){
        if(inodes[i].ref == 0){
            new_inode = &inodes[i];
            new_inode->no = (int)no;
            new_inode->ref = 1;
            new_inode->del = 0;

            new_inode->dinode = old_inode->dinode;

            assert(new_inode != NULL && new_inode->dinode != NULL);
            // 在活动 dinode 数组中查找或创建对应项
            bool found = false;
            for(int j = 0; j < DINODE_NUM; j++) {
                if(open_dinodes[j].no == no) {
                    found = true;
                    break;
                }
            }
            if(found) break;
            //这里应该到不了，毕竟old_inode的dinode应该是活动的
            // 如果还没有在活动 dinode 数组中，添加它
            for (int j = 0; j < DINODE_NUM; j++) {
                if (open_dinodes[j].no == 0) {
                    open_dinodes[j].no = old_inode->no;
                    memcpy(&open_dinodes[j].dinode, old_inode->dinode, sizeof(dinode_t));
                    break;
                }
            }
            break;
        }
    }
    assert(new_inode != NULL && new_inode->dinode != NULL);
//    diread(new_inode->dinode, no);
    iclose(parent);
    return new_inode;
}

int ififoaddr(inode_t *inode){
    assert(inode);
    assert(inode->dinode);
    return (int)inode->dinode->pipe;
}

void isetfifo(inode_t *ip, void *pipe){
    assert(ip);
    assert(ip->dinode);
    ip->dinode->pipe = (uint32_t)pipe;
    iupdate(ip);
}

#endif
