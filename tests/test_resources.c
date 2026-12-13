/* 资源测试：拦截正式源码的分配和文件接口，逐个注入失败，并统计未释放对象。 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <conio.h>
#include <windows.h>
static void *blocks[20000];static int blocks_count, calls, fail_at, bad_free, open_count;
static int find_block(void *p){for(int i=0;i<blocks_count;i++)if(blocks[i]==p)return i;return -1;}
static int should_fail(void){++calls;return fail_at&&calls==fail_at;}
static void *test_malloc(size_t n){if(should_fail())return NULL;void *p=malloc(n);if(p)blocks[blocks_count++]=p;return p;}
static void *test_calloc(size_t n,size_t m){if(should_fail())return NULL;void *p=calloc(n,m);if(p)blocks[blocks_count++]=p;return p;}
static void *test_realloc(void *p,size_t n){if(should_fail())return NULL;int i=find_block(p);if(p&&i<0){bad_free=1;return NULL;}void *q=realloc(p,n);if(q){if(p)blocks[i]=q;else blocks[blocks_count++]=q;}return q;}
static void test_free(void *p){if(!p)return;int i=find_block(p);if(i<0){bad_free=1;return;}blocks[i]=blocks[--blocks_count];free(p);}
static int fail_score_write;
static FILE *test_fopen(const char *p,const char *m){if(fail_score_write&&strcmp(p,"snake_scores.txt")==0&&strcmp(m,"w")==0){errno=EACCES;return NULL;}FILE *f=fopen(p,m);if(f)++open_count;return f;}
static int test_fclose(FILE *f){--open_count;return fclose(f);}
#define malloc test_malloc
#define calloc test_calloc
#define realloc test_realloc
#define free test_free
#define fopen test_fopen
#define fclose test_fclose
#define main snake_app_main
#include "../snake.c"
#undef main
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef fopen
#undef fclose
static int passed,failed;
#define CHECK(n,c) do{if(c){++passed;printf("PASS %s\n",n);}else{++failed;printf("FAIL %s blocks=%d files=%d calls=%d\n",n,blocks_count,open_count,calls);}}while(0)
static int fresh(Game *g){char why[256];return load_map("maps/training.snake",g,why,sizeof why);}
static void scenario(void){
 Game g;History h={0};TurnList t={0};Direction d;
 if(!fresh(&g))return;
 init_record(&t,&g);
 if(!setup_obstacles(&g)){free_game(&g);return;}
 /* 覆盖快照、记录、增长、寻路和撤销，无论在哪个位置失败都执行清理。 */
 if(bfs_direction(&g,&d)>0)step_game(&g,1,d,&h,&t);
 if(g.status==GAME_RUNNING)step_game(&g,1,DIR_RIGHT,&h,&t);
 if(h.count)undo_step(&h,&g);
 free_history(&h);test_free(t.items);free_game(&g);
}
int main(void){
 Game g;char why[256];History h={0};Direction d;TurnList t={0};
 for(int n=1;n<=2;n++){calls=0;fail_at=n;int ok=load_map("maps/training.snake",&g,why,sizeof why);CHECK("map_allocation_failure_cleans_everything",!ok&&strstr(why,"memory")&&blocks_count==0&&open_count==0);}
 fail_at=0;fresh(&g);calls=0;fail_at=1;CHECK("obstacle_alloc_failure_safe",!setup_obstacles(&g));free_game(&g);CHECK("obstacle_cleanup",blocks_count==0);
 for(int n=1;n<=3;n++){fail_at=0;fresh(&g);calls=0;fail_at=n;CHECK("BFS_each_allocation_failure",bfs_direction(&g,&d)==-1&&g.steps==0);free_game(&g);CHECK("BFS_cleanup",blocks_count==0);}
 for(int n=1;n<=2;n++){fail_at=0;fresh(&g);calls=0;fail_at=n;step_game(&g,0,DIR_RIGHT,&h,NULL);CHECK("snapshot_allocation_failure",g.reason==END_MEMORY&&g.steps==0&&h.count==0);free_history(&h);free_game(&g);CHECK("snapshot_cleanup",blocks_count==0);}
 fail_at=0;fresh(&g);step_game(&g,0,g.direction,NULL,NULL);calls=0;fail_at=1;step_game(&g,0,g.direction,NULL,NULL);CHECK("growth_allocation_failure_safe",g.reason==END_MEMORY&&g.length==3&&g.score==0&&g.body[0].x==4);free_game(&g);CHECK("growth_cleanup",blocks_count==0);
 fail_at=0;fresh(&g);step_game(&g,0,g.direction,&h,NULL);calls=0;fail_at=1;CHECK("undo_failure_state_and_stack_unchanged",undo_step(&h,&g)==-1&&g.steps==1&&h.count==1&&g.body[0].x==4);free_history(&h);free_game(&g);CHECK("undo_cleanup",blocks_count==0);
 fail_at=0;fresh(&g);init_record(&t,&g);calls=0;fail_at=1;step_game(&g,1,DIR_DOWN,NULL,&t);CHECK("record_allocation_failure_safe",g.reason==END_MEMORY&&g.steps==0&&t.count==0);test_free(t.items);memset(&t,0,sizeof t);free_game(&g);
 /* 先生成合法的两次转向回放，再逐个注入加载时的分配失败。 */
 fail_at=0;fresh(&g);init_record(&t,&g);step_game(&g,1,DIR_DOWN,NULL,&t);step_game(&g,1,DIR_RIGHT,NULL,&t);g.status=GAME_QUIT;g.reason=END_QUIT;save_replay(&t,&g);test_free(t.items);free_game(&g);
 calls=0;CHECK("replay_baseline",replay_game("maps/training.snake"));int replay_calls=calls;
 for(int n=1;n<=replay_calls;n++){calls=0;fail_at=n;CHECK("replay_each_allocation_failure",!replay_game("maps/training.snake"));CHECK("replay_cleanup",blocks_count==0&&open_count==0);}
 fail_at=0;calls=0;scenario();int total=calls;CHECK("mixed_path_baseline_cleanup",blocks_count==0&&open_count==0&&!bad_free);
 for(int n=1;n<=total;n++){calls=0;fail_at=n;scenario();CHECK("mixed_path_failure_cleanup",blocks_count==0&&open_count==0&&!bad_free);}
 fail_at=0;for(int i=0;i<100;i++)scenario();CHECK("100_restarts_tracked_no_live_allocations_or_files",blocks_count==0&&open_count==0&&!bad_free);
 fail_at=0;fresh(&g);fail_score_write=1;save_score(&g);CHECK("score_write_denied_does_not_change_game",g.steps==0&&g.score==0&&open_count==0);fail_score_write=0;free_game(&g);
 printf("RESOURCE RESULT passed=%d failed=%d baseline_allocations=%d\n",passed,failed,total);return failed?1:0;
}
