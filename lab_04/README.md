# Лабораторная работа № 4. Маршрутизация OSPF и BGP

Собрать схему с фотографий в Cisco Packet Tracer. Настроить OSPF area 0 внутри `AS65001`, eBGP между `AS65001` и `AS65002` и проверить, что после отключения одной линии OSPF выбирает резервный путь. Для адресации используется `10.73.x.0/24` с рисунка и вариант `x = 3`. [Топология](topology.md) · [IP-адреса](addresses.md) · [Теория](theory.md) · [Методичка](routing.pdf)

## 1. Разместить и назвать устройства

```text
              [R1]---------------------[R5]
              /  \                      /  \
          [R2]    [R3]             [SW3]    [SW4]
              \  /                   |        |
              [R4]                 [PC3]    [PC4]
              /  \
         [SW1]    [SW2]
           |        |
         [PC1]    [PC2]
```

1. В Packet Tracer выбрать **File → New**, рабочую область **Logical** и режим **Realtime**.
2. В **Network Devices → Routers** выбрать модель `2811` и добавить пять маршрутизаторов. Если модель скрыта, в **Options → Preferences** отключить **Hide Legacy Equipment**. Разместить `R1` наверху ромба, `R2` слева, `R3` справа, `R4` внизу, а `R5` отдельно справа от ромба.
3. В **Network Devices → Switches** добавить четыре `2960-24TT`, в **End Devices** — четыре `PC-PT`. Поставить `SW1` и `SW2` под `R4`, `SW3` и `SW4` под `R5`, под каждым коммутатором — ПК с тем же номером.
4. Щёлкнуть по каждому устройству и присвоить ему имя из схемы в **Config → Settings → Display Name**.

## 2. Установить модули и подключить кабели

1. Открыть `R1` и перейти на вкладку **Physical**. Выключить устройство кнопкой питания на изображении корпуса. Из списка **MODULES** перетащить по одному `HWIC-2T` в слоты `0` и `1`, затем включить питание.
2. На `R2`, `R3`, `R4` и `R5` тем же способом установить по одному `HWIC-2T` в слот `0`. У каждого маршрутизатора должны появиться `Serial0/0/0` и `Serial0/0/1`, у `R1` дополнительно `Serial0/1/0` и `Serial0/1/1`. Номера видны при выборе порта или в `show ip interface brief` в CLI. Если номер отличается, сверить слот модуля до подключения кабеля. [Модули маршрутизатора 2811 в Packet Tracer](https://tutorials.ptnetacad.net/help/default/devicesAndModules_routers.htm)
3. В **Connections** (значок молнии) выбрать кабель из таблицы, щёлкнуть по устройству из колонки 1 и выбрать его порт, затем сделать то же для колонки 2. Для **Serial DCE** порядок важен. Первый конец получает роль DCE и значок часов возле порта. Именно на нём команды настройки зададут `clock rate`. Для отображения портов можно включить **Options → Preferences → Interface → Always Show Port Labels in Logical Workspace**. [Кабели и сторона DCE в Packet Tracer](https://tutorials.ptnetacad.net/help/default/connectionsLinks.htm)

| Устройство 1 | Порт устройства 1 | Устройство 2 | Порт устройства 2 | Тип кабеля |
| --- | --- | --- | --- | --- |
| `R1` | `Serial0/0/0` | `R2` | `Serial0/0/0` | Serial DCE |
| `R1` | `Serial0/0/1` | `R3` | `Serial0/0/0` | Serial DCE |
| `R2` | `Serial0/0/1` | `R4` | `Serial0/0/0` | Serial DCE |
| `R3` | `Serial0/0/1` | `R4` | `Serial0/0/1` | Serial DCE |
| `R1` | `Serial0/1/0` | `R5` | `Serial0/0/0` | Serial DCE |
| `R4` | `FastEthernet0/0` | `SW1` | `FastEthernet0/1` | Copper Straight-Through |
| `SW1` | `FastEthernet0/2` | `PC1` | `FastEthernet0` | Copper Straight-Through |
| `R4` | `FastEthernet0/1` | `SW2` | `FastEthernet0/1` | Copper Straight-Through |
| `SW2` | `FastEthernet0/2` | `PC2` | `FastEthernet0` | Copper Straight-Through |
| `R5` | `FastEthernet0/0` | `SW3` | `FastEthernet0/1` | Copper Straight-Through |
| `SW3` | `FastEthernet0/2` | `PC3` | `FastEthernet0` | Copper Straight-Through |
| `R5` | `FastEthernet0/1` | `SW4` | `FastEthernet0/1` | Copper Straight-Through |
| `SW4` | `FastEthernet0/2` | `PC4` | `FastEthernet0` | Copper Straight-Through |

## 3. Настроить пароли устройств

Щёлкнуть по устройству, открыть вкладку **CLI**, щёлкнуть внутри терминала и нажать **Enter**. Если появится вопрос о первоначальной настройке `Would you like to enter the initial configuration dialog? [yes/no]`, ввести `no`. На `Press RETURN to get started!` нажать **Enter**.

Вставить соответствующий блок при приглашении `Switch>` или `Router>`. Если приглашение уже заканчивается на `#`, начать со строки `configure terminal`. Если после вставки последняя строка `end` осталась в буфере, нажать **Enter**. Пароли приведены в таблице 3 методички. [Методичка, с. 6](routing.pdf#page=6)

### Маршрутизаторы R1–R5

Открыть **CLI** каждого маршрутизатора по очереди и выполнить один и тот же блок.

```text
enable
configure terminal
enable password iu7
enable secret cisco
line console 0
 password console
 login
 exit
line vty 0 4
 password vty
 login
 exit
service password-encryption
end
```

### Коммутаторы SW1–SW4

Открыть **CLI** каждого коммутатора по очереди и выполнить этот блок. Для передачи кадров используются порты `Fa0/1` и `Fa0/2` в VLAN 1.

```text
enable
configure terminal
enable password iu7
enable secret cisco
line console 0
 password console
 login
 exit
line vty 0 15
 password vty
 login
 exit
service password-encryption
end
```

Следующие команды вводятся при приглашении `#`. Если при открытии консоли запрошен пароль, ввести `console`. Если виден режим `>`, выполнить `enable` и на запрос пароля ввести `cisco`.

## 4. Включить интерфейсы и назначить IP-адреса

В **CLI** каждого маршрутизатора выполнить его блок целиком. На последовательных портах обеих сторон включается PPP. Тактирование `clock rate 64000` задаётся на стороне DCE, то есть на первом устройстве каждой строки с кабелем Serial DCE из шага 2.

### R1

```text
configure terminal
hostname R1
interface serial0/0/0
 ip address 10.73.3.1 255.255.255.0
 encapsulation ppp
 clock rate 64000
 no shutdown
 exit
interface serial0/0/1
 ip address 10.73.4.1 255.255.255.0
 encapsulation ppp
 clock rate 64000
 no shutdown
 exit
interface serial0/1/0
 ip address 10.73.7.1 255.255.255.0
 encapsulation ppp
 clock rate 64000
 no shutdown
 exit
end
```

### R2

```text
configure terminal
hostname R2
interface serial0/0/0
 ip address 10.73.3.2 255.255.255.0
 encapsulation ppp
 no shutdown
 exit
interface serial0/0/1
 ip address 10.73.5.1 255.255.255.0
 encapsulation ppp
 clock rate 64000
 no shutdown
 exit
end
```

### R3

```text
configure terminal
hostname R3
interface serial0/0/0
 ip address 10.73.4.2 255.255.255.0
 encapsulation ppp
 no shutdown
 exit
interface serial0/0/1
 ip address 10.73.6.1 255.255.255.0
 encapsulation ppp
 clock rate 64000
 no shutdown
 exit
end
```

### R4

```text
configure terminal
hostname R4
interface serial0/0/0
 ip address 10.73.5.2 255.255.255.0
 encapsulation ppp
 no shutdown
 exit
interface serial0/0/1
 ip address 10.73.6.2 255.255.255.0
 encapsulation ppp
 no shutdown
 exit
interface fastethernet0/0
 ip address 10.73.8.1 255.255.255.0
 no shutdown
 exit
interface fastethernet0/1
 ip address 10.73.9.1 255.255.255.0
 no shutdown
 exit
end
```

### R5

```text
configure terminal
hostname R5
interface serial0/0/0
 ip address 10.73.7.2 255.255.255.0
 encapsulation ppp
 no shutdown
 exit
interface fastethernet0/0
 ip address 10.73.10.1 255.255.255.0
 no shutdown
 exit
interface fastethernet0/1
 ip address 10.73.11.1 255.255.255.0
 no shutdown
 exit
end
```

### Проверить линки между маршрутизаторами

На `R1`–`R5` в **CLI** выполнить `show ip interface brief`. Все порты, подключённые по таблице, должны быть `up/up`. Если последовательный линк не поднялся, сверить оба порта кабеля, команду `no shutdown`, `encapsulation ppp` на обоих концах и `clock rate 64000` на стороне DCE. Сторону DCE можно проверить по значку часов или командой `show controllers serial` с номером порта, например `show controllers serial 0/0/0` на `R1`.

| Устройство и окно | Команда | Кто должен ответить |
| --- | --- | --- |
| `R1` · **CLI** | `ping 10.73.3.2` | `R2` |
| `R1` · **CLI** | `ping 10.73.4.2` | `R3` |
| `R1` · **CLI** | `ping 10.73.7.2` | `R5` |
| `R4` · **CLI** | `ping 10.73.5.1` | `R2` |
| `R4` · **CLI** | `ping 10.73.6.1` | `R3` |

### Настроить ПК и проверить их шлюзы

На каждом ПК открыть **Desktop → IP Configuration**, выбрать **Static** и ввести значения из таблицы. Для проверки открыть на том же ПК **Desktop → Command Prompt** и выполнить `ping` из последней колонки. При первом запросе возможен тайм-аут во время ARP, поэтому при необходимости повторить команду.

| ПК | IPv4 Address | Subnet Mask | Default Gateway | Команда проверки |
| --- | --- | --- | --- | --- |
| `PC1` | `10.73.8.10` | `255.255.255.0` | `10.73.8.1` | `ping 10.73.8.1` |
| `PC2` | `10.73.9.10` | `255.255.255.0` | `10.73.9.1` | `ping 10.73.9.1` |
| `PC3` | `10.73.10.10` | `255.255.255.0` | `10.73.10.1` | `ping 10.73.10.1` |
| `PC4` | `10.73.11.10` | `255.255.255.0` | `10.73.11.1` | `ping 10.73.11.1` |

## 5. Настроить OSPF внутри AS65001

Вставить готовые блоки в **CLI** устройств `R1`–`R4`. Стоимость одного линка через `R2` — 10, через `R3` — 20. Поэтому между `R1` и `R4` сначала используется ветка через `R2`. `R4` объявляет обе сети своих ПК в area 0 через пассивные Ethernet-интерфейсы.

### R1

```text
configure terminal
interface serial0/0/0
 ip ospf cost 10
 exit
interface serial0/0/1
 ip ospf cost 20
 exit
router ospf 1
 router-id 10.255.0.1
 network 10.73.3.0 0.0.0.255 area 0
 network 10.73.4.0 0.0.0.255 area 0
 exit
end
```

### R2

```text
configure terminal
interface serial0/0/0
 ip ospf cost 10
 exit
interface serial0/0/1
 ip ospf cost 10
 exit
router ospf 1
 router-id 10.255.0.2
 network 10.73.3.0 0.0.0.255 area 0
 network 10.73.5.0 0.0.0.255 area 0
 exit
end
```

### R3

```text
configure terminal
interface serial0/0/0
 ip ospf cost 20
 exit
interface serial0/0/1
 ip ospf cost 20
 exit
router ospf 1
 router-id 10.255.0.3
 network 10.73.4.0 0.0.0.255 area 0
 network 10.73.6.0 0.0.0.255 area 0
 exit
end
```

### R4

```text
configure terminal
interface serial0/0/0
 ip ospf cost 10
 exit
interface serial0/0/1
 ip ospf cost 20
 exit
router ospf 1
 router-id 10.255.0.4
 network 10.73.5.0 0.0.0.255 area 0
 network 10.73.6.0 0.0.0.255 area 0
 network 10.73.8.0 0.0.0.255 area 0
 network 10.73.9.0 0.0.0.255 area 0
 passive-interface fastethernet0/0
 passive-interface fastethernet0/1
 exit
end
```

### Проверить OSPF

На `R1`–`R4` в **CLI** выполнить `show ip ospf neighbor`. После сходимости у каждого маршрутизатора должны быть два соседа в состоянии `FULL`. В `show ip route` на `R1` должны появиться маршруты `O` к `10.73.8.0/24` и `10.73.9.0/24` через `10.73.3.2` (`R2`). Если соседей нет, вернуться к проверке последовательных линков, затем сверить маски и область `0` у обоих концов.

## 6. Настроить BGP между двумя AS

На `R1` объявляются две LAN из таблицы маршрутизации OSPF. На `R5` объявляются две непосредственно подключённые LAN. Подсеть `10.73.7.0/24` служит для связи BGP-соседей. [Справочник команд Cisco 2800 в Packet Tracer](https://tutorials.ptnetacad.net/help/default/commandReference/2800_12.3.html)

### R1 · CLI

```text
configure terminal
router bgp 65001
 neighbor 10.73.7.2 remote-as 65002
 network 10.73.8.0 mask 255.255.255.0
 network 10.73.9.0 mask 255.255.255.0
 exit
router ospf 1
 redistribute bgp 65001 subnets
 exit
end
```

Команда `redistribute bgp 65001 subnets` передаёт маршруты, изученные `R1` по eBGP, в OSPF, чтобы `R4` получил сведения о сетях `PC3` и `PC4`.

### R5 · CLI

```text
configure terminal
router bgp 65002
 neighbor 10.73.7.1 remote-as 65001
 network 10.73.10.0 mask 255.255.255.0
 network 10.73.11.0 mask 255.255.255.0
 exit
end
```

### Проверить обмен маршрутами и связь между ПК

Выполнить эти проверки по порядку после настройки BGP на `R1` и `R5`. Команды `show` вводить на вкладке **CLI** при приглашении с `#`.

#### 1. Проверить, что R1 и R5 установили сессию BGP

Открыть **CLI** на `R1` и выполнить команду. Затем открыть **CLI** на `R5` и выполнить ту же команду.

```text
show ip bgp summary
```

Внизу вывода найти таблицу с колонками `Neighbor`, `AS` и `State/PfxRcd`. На каждом маршрутизаторе должна быть одна строка соседа.

| Где выполнена команда | `Neighbor` | `AS` |
| --- | --- | --- |
| `R1` | `10.73.7.2` | `65002` |
| `R5` | `10.73.7.1` | `65001` |

Число в `State/PfxRcd` означает, что сессия установлена. В Packet Tracer в этой схеме на `R1` может отображаться `4`. Проверить маршруты от соседа можно по строкам `B` в `show ip route` на следующем шаге. [Описание `show ip bgp summary` в Cisco IOS](https://www.cisco.com/c/en/us/td/docs/ios-xml/ios/iproute_bgp/command/irg-cr-book/bgp-s1.html)

Если сразу после настройки в `State/PfxRcd` стоит `Idle` или `Active`, подождать немного и повторить команду. Если состояние сохраняется или строки соседа нет, выполнить `ping 10.73.7.2` на `R1`. Затем выполнить `show running-config` на обоих маршрутизаторах и найти строку `neighbor 10.73.7.2 remote-as 65002` на `R1` и `neighbor 10.73.7.1 remote-as 65001` на `R5`.

#### 2. Найти маршруты BGP на R1 и R5

В **CLI** на `R1`, затем на `R5` выполнить команду.

```text
show ip route
```

У нужных строк слева должен стоять код `B` (маршрут получен по BGP), а после `via` — адрес соседнего маршрутизатора. Вместо `...` в выводе будут числовые значения в квадратных скобках. Маска `/24` может быть указана в заголовке группы маршрутов.

На `R1` найти обе сети за `R5`, в которых находятся `PC3` и `PC4`.

```text
B  10.73.10.0/24 ... via 10.73.7.2
B  10.73.11.0/24 ... via 10.73.7.2
```

На `R5` найти обе сети за `R4`, в которых находятся `PC1` и `PC2`.

```text
B  10.73.8.0/24 ... via 10.73.7.1
B  10.73.9.0/24 ... via 10.73.7.1
```

Если нужного маршрута `B` нет, выполнить `show ip route` на соседе, который объявляет эту сеть. На `R1` маршруты к `10.73.8.0/24` и `10.73.9.0/24` должны иметь код `O` (получены по OSPF). На `R5` маршруты к `10.73.10.0/24` и `10.73.11.0/24` должны иметь код `C` (подключены напрямую). Сверить адрес сети и маску `/24` с командами `network` в настройке BGP. [Объявление сетей в BGP, Cisco](https://www.cisco.com/c/en/us/support/docs/ip/border-gateway-protocol-bgp/26634-bgp-toc.html)

#### 3. Проверить, что R4 получил маршруты через OSPF

Открыть **CLI** на `R4` и выполнить команду.

```text
show ip route
```

Найти те же две сети за `R5`, которые на `R1` отмечены кодом `B`. На `R4` их код будет `O E2`, потому что `R1` передаёт маршруты BGP в OSPF. Адрес `10.73.5.1` после `via` принадлежит `R2`. По этому пути `R4` отправляет пакеты к `R1`.

```text
O E2  10.73.10.0/24 ... via 10.73.5.1
O E2  10.73.11.0/24 ... via 10.73.5.1
```

Если на `R1` обе строки `B` есть, а на `R4` нет строк `O E2`, выполнить `show running-config` на `R1` и найти под `router ospf 1` строку `redistribute bgp 65001 subnets`. Если строка есть, выполнить `show ip ospf neighbor` на `R1` и `R4`. На каждом из них должно быть два соседа в состоянии `FULL`, как в пункте 5.

#### 4. Проверить связь между компьютерами

На каждом ПК из таблицы открыть **Desktop → Command Prompt** и выполнить команду из его строки. В выводе должны появиться строки `Reply from` с адресом ПК назначения.

| Где открыть командную строку | Что ввести | Какой ответ искать |
| --- | --- | --- |
| `PC1` | `ping 10.73.10.10` | `Reply from 10.73.10.10` (`PC3`) |
| `PC2` | `ping 10.73.11.10` | `Reply from 10.73.11.10` (`PC4`) |
| `PC3` | `ping 10.73.9.10` | `Reply from 10.73.9.10` (`PC2`) |

Если первый запрос дал `Request timed out`, повторить `ping`. Первый пакет может потеряться, пока ПК узнаёт MAC-адрес шлюза через ARP. Если ответа по-прежнему нет, проверить пинг до собственного шлюза на обоих ПК. Когда все три проверки между ПК проходят, перейти к пункту 7. [Команды для проверки шлюзов в пункте 4](#настроить-пк-и-проверить-их-шлюзы)

## 7. Проверить переключение OSPF на резервный путь

### PC1 · проверить исходный путь

На `PC1` открыть **Desktop → Command Prompt** и выполнить команду. Ожидаемый путь до `PC3` проходит через `R4 → R2 → R1 → R5`.

```text
tracert 10.73.10.10
```

### R4 · отключить линк к R2

Щёлкнуть по `R4` на схеме, открыть вкладку **CLI** и при приглашении `R4#` ввести блок. Он отключает `Serial0/0/0`. После сходимости снова выполнить `show ip route` на `R4`. У маршрутов к `10.73.10.0/24` и `10.73.11.0/24` следующий переход должен смениться на `10.73.6.1` (`R3`).

```text
configure terminal
interface serial0/0/0
 shutdown
 exit
end
show ip route
```

### PC1 · проверить связь по резервной ветке

Вернуться на `PC1` в **Desktop → Command Prompt** и выполнить команды. `PC3` должен отвечать, а путь должен проходить через `R4 → R3 → R1 → R5`.

```text
ping 10.73.10.10
tracert 10.73.10.10
```

### R4 · включить линк обратно

Вернуться в **CLI** `R4` и при приглашении `R4#` выполнить блок. Когда соседство с `R2` снова станет `FULL`, повторить `show ip route` в том же окне. У внешних маршрутов следующим переходом снова будет `10.73.5.1` (`R2`).

```text
configure terminal
interface serial0/0/0
 no shutdown
 exit
end
show ip ospf neighbor
show ip route
```

## 8. Выполнить итоговую проверку связи

После восстановления линка `R4`–`R2` открыть **Desktop → Command Prompt** на каждом ПК. Выполнить команды из его строки по одной. Таблица проверяет четыре шлюза и все пары ПК в обоих направлениях.

| Откуда | Свой шлюз | До PC1 | До PC2 | До PC3 | До PC4 |
| --- | --- | --- | --- | --- | --- |
| `PC1` | `ping 10.73.8.1` | — | `ping 10.73.9.10` | `ping 10.73.10.10` | `ping 10.73.11.10` |
| `PC2` | `ping 10.73.9.1` | `ping 10.73.8.10` | — | `ping 10.73.10.10` | `ping 10.73.11.10` |
| `PC3` | `ping 10.73.10.1` | `ping 10.73.8.10` | `ping 10.73.9.10` | — | `ping 10.73.11.10` |
| `PC4` | `ping 10.73.11.1` | `ping 10.73.8.10` | `ping 10.73.9.10` | `ping 10.73.10.10` | — |

Для каждой команды ожидаются ответы `Reply from`. Если первый запуск дал тайм-аут во время ARP, повторить команду. При повторном тайм-ауте проверить связь с собственным шлюзом на обоих ПК. Если оба шлюза отвечают, а между AS связи нет, вернуться к проверке маршрутов `B` и `O E2` в шаге 6. Сохранять проект после успешного прохождения всей таблицы.

## 9. Сохранить проект

1. На маршрутизаторах `R1`–`R5` и коммутаторах `SW1`–`SW4` в **CLI** при приглашении `#` выполнить `copy running-config startup-config`. На вопрос `Destination filename [startup-config]?` нажать **Enter**.
2. В главном окне Packet Tracer выбрать **File → Save As**, открыть папку `lab04` и сохранить файл как `lab04.pkt`.
