# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

accounts — 柜台账号从本地账号文件或环境变量读取，代码和仓库里不放账号密码。

账号文件：JSON，布局同 config/ctp_config.example.json，exchanges 下按名字放各个账号：
    {"exchanges": {"td_ctp": {"type": "ctp", "ip": "tcp://...", "broker": "...", "user": "...",
                              "password": "...", "appid": "...", "authcode": "..."}, ...}}
  type 取 ctp / ustp / rem / xtp 等，对应 mkt.Td / mkt.Md 的同名类型；其余字段原样作为 mkt.Td / mkt.Md 的参数。
  命名约定：行情账号 md_<名字>，交易账号 td_<名字>（tool.get_md / get_td 按此查）。

文件位置：环境变量 PLOUTUS_CTP_CONFIG 指定；没指定时从当前目录、再从本模块所在目录逐级往上找 config/ctp_config.json。
文件必须只有属主能读写（chmod 600），组或其他用户有任何权限时拒绝读取。

环境变量：PLOUTUS_ACCOUNT_<名字>_<字段> 覆盖文件里的同名字段（名字保持大小写，非字母数字换成下划线；字段大写），
  如 PLOUTUS_ACCOUNT_td_ctp_PASSWORD。名字区分大小写（td_ctp 和 td_CTP 是两个账号），环境变量也一样。
  没有账号文件时也可以全部用环境变量给，至少要 type、ip、user、password。
'''

import json
import os
import re
import stat

__all__ = ['AccountError', 'config_path', 'load', 'names', 'td', 'md']

_FIELDS = ('type', 'ip', 'broker', 'user', 'password', 'product', 'auth', 'location', 'investor', 'appid', 'authcode')
_TD_ARGS = ('ip', 'broker', 'user', 'password', 'product', 'auth', 'location', 'investor', 'appid', 'authcode')
_MD_ARGS = ('ip', 'broker', 'user', 'password', 'location')
_REQUIRED = ('type', 'ip', 'user', 'password')


class AccountError(Exception):
    pass


def _native(value):
    # Python 2 的 json 读出来是 unicode，mkt 里 str.encode(...) 只收 str
    if not isinstance(value, str):
        try:
            return value.encode('utf-8')
        except AttributeError:
            return str(value)
    return value


def config_path():
    '''账号文件路径；找不到时返回 None。'''
    explicit = os.environ.get('PLOUTUS_CTP_CONFIG')
    if explicit:
        return os.path.abspath(explicit)

    for start in (os.getcwd(), os.path.dirname(os.path.abspath(__file__))):
        folder = start
        while True:
            candidate = os.path.join(folder, 'config', 'ctp_config.json')
            if os.path.isfile(candidate):
                return candidate
            parent = os.path.dirname(folder)
            if parent == folder:
                break
            folder = parent
    return None


def _check_private(path):
    mode = os.stat(path).st_mode
    if mode & (stat.S_IRWXG | stat.S_IRWXO):
        raise AccountError('account file %s has mode %03o: group or others can read the passwords; '
                           'run chmod 600 %s' % (path, mode & 0o777, path))


def _read_file():
    path = config_path()
    if not path:
        return None, {}
    if not os.path.isfile(path):
        raise AccountError('account file %s (PLOUTUS_CTP_CONFIG) not found' % path)
    _check_private(path)
    with open(path) as f:
        root = json.load(f)
    exchanges = root.get('exchanges') if isinstance(root, dict) else None
    if not isinstance(exchanges, dict):
        raise AccountError('account file %s has no "exchanges" object' % path)
    return path, exchanges


def _env_key(name, field):
    return 'PLOUTUS_ACCOUNT_%s_%s' % (re.sub(r'[^0-9A-Za-z]', '_', name), field.upper())


def names():
    '''账号文件里的全部账号名。'''
    return sorted(_read_file()[1].keys())


def load(name):
    '''按名字取一个账号：文件里的字段，再用环境变量逐项覆盖。'''
    path, exchanges = _read_file()
    entry = dict((k, _native(v)) for k, v in (exchanges.get(name) or {}).items())
    for field in _FIELDS:
        value = os.environ.get(_env_key(name, field))
        if value is not None:
            entry[field] = value

    missing = [field for field in _REQUIRED if not entry.get(field)]
    if missing:
        where = path or 'no account file (set PLOUTUS_CTP_CONFIG or create config/ctp_config.json)'
        raise AccountError('account %s is missing %s; looked in %s and %s' % (
            name, ', '.join(missing), where, ', '.join(_env_key(name, f) for f in missing)))
    return entry


def _type_of(cls, entry, name):
    kind = getattr(cls, str(entry['type']).upper(), None)
    if kind is None:
        raise AccountError('account %s has type %s, which %s does not support' % (name, entry['type'], cls.__name__))
    return kind


def td(name, **overrides):
    '''按账号名建 mkt.Td；overrides 覆盖账号里的同名参数。'''
    from . import mkt
    entry = load(name)
    entry.update(overrides)
    args = dict((k, entry[k]) for k in _TD_ARGS if k in entry)
    args.setdefault('broker', '')
    return mkt.Td(type=_type_of(mkt.Td, entry, name), **args)


def md(name, **overrides):
    '''按账号名建 mkt.Md；overrides 覆盖账号里的同名参数。'''
    from . import mkt
    entry = load(name)
    entry.update(overrides)
    args = dict((k, entry[k]) for k in _MD_ARGS if k in entry)
    return mkt.Md(type=_type_of(mkt.Md, entry, name), **args)
