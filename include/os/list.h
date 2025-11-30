/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * * Copyright (C) 2018 Institute of Computing
 * Technology, CAS Author : Han Shukai (email :
 * hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * * Changelog: 2019-8 Reimplement queue.h.
 * Provide Linux-style doube-linked list instead of original
 * unextendable Queue implementation. Luming
 * Wang(wangluming@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use,
 * copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * */

#ifndef INCLUDE_LIST_H_
#define INCLUDE_LIST_H_

#include <type.h>

// double-linked list
typedef struct list_node {
    struct list_node *next, *prev;
} list_node_t;

typedef list_node_t list_head;

// LIST_HEAD is used to define the head of a list.
#define LIST_HEAD(name) struct list_node name = {&(name), &(name)}

/* TODO: [p2-task1] implement your own list API */
// 初始化链表头节点
#define INIT_LIST_HEAD(ptr)  \
    do {                     \
        (ptr)->next = (ptr); \
        (ptr)->prev = (ptr); \
    } while (0)

// 获取结构体成员在结构体中的偏移量
#define offsetof(type, member) ((size_t) & ((type *)0)->member)

// 获取链表节点对应的实际数据结构
// ptr: 指向链表节点的指针
// type: 链表节点所属的结构体类型
// member: 结构体中链表节点的成员名
#define list_entry(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

// 检查链表是否为空（仅包含一个伪链表节点）
#define list_empty(list) ((list)->next == (list))

// 遍历链表节点
#define list_for_each(node, head) \
    for (node = (head)->next; node != (head); node = node->next)

// 安全地遍历链表节点，在遍历过程中可以添加或删除节点
#define list_for_each_safe(node, q, head)                     \
    for (node = (head)->next, q = node->next; node != (head); \
         node = q, q = node->next)

// 遍历链表中的每个数据结构实体
#define list_for_each_entry(pos, head, member)                 \
    for (pos = list_entry((head)->next, typeof(*pos), member); \
         &pos->member != (head);                               \
         pos = list_entry(pos->member.next, typeof(*pos), member))

// 安全地遍历链表，在遍历过程中可以添加或删除节点
// pos: 指向当前数据结构实体的指针
// q: 用于临时存储下一个节点的指针，防止在遍历过程中被修改
// head: 链表头节点指针
// member: 结构体中链表节点的成员名
#define list_for_each_entry_safe(pos, q, head, member)          \
    for (pos = list_entry((head)->next, typeof(*pos), member),  \
        q = list_entry(pos->member.next, typeof(*pos), member); \
         &pos->member != (head);                                \
         pos = q, q = list_entry(pos->member.next, typeof(*q), member))

// 在 prev 和 next 之间插入一个新节点
static inline void list_insert(list_head *new, list_head *prev, list_head *next) {
    next->prev = new;
    prev->next = new;
    new->next = next;
    new->prev = prev;
}

// 在链表头部添加一个节点
static inline void list_add_head(list_head *new, list_head *head) {
    list_insert(new, head, head->next);
}

// 在链表尾部添加一个节点
static inline void list_add_tail(list_head *new, list_head *head) {
    list_insert(new, head->prev, head);
}

// 从链表中删除一个节点（注意：仅从链表中移除节点，不释放分配的内存）
static inline void list_delete(list_head *entry) {
    entry->next->prev = entry->prev;
    entry->prev->next = entry->next;
    entry->next = entry->prev = entry;
}

// 从链表头部弹出一个节点并返回该节点指针，若链表为空则返回 NULL
static inline list_head *list_pop(list_head *head) {
    if (list_empty(head))
        return NULL;
    list_head *first = head->next;
    list_delete(first);
    return first;
}

// 获取链表头部节点但不弹出，若链表为空则返回 NULL
static inline list_head *list_top(list_head *head) {
    if (list_empty(head))
        return NULL;
    list_head *first = head->next;
    return first;
}

#endif
